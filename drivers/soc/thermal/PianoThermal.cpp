// SPDX-License-Identifier: BSD-2-Clause-Patent
// Origin: lenzhang/UniXNU-xiaomipad8pro@2438556c77c90c22c7b76e57eb8b40c44b35f1af
// GPU ceiling ABI and SCMI/TSENS transport follow PianoThermal, copyright 2026 Leo Zhang.
// Hardware reference: linux-sm8750 658c139dd9f3f51acd019545febb65f7a7956be2,
// drivers/thermal/qcom/tsens-v2.c and arch/arm64/boot/dts/qcom/sm8750-erhai.dts.
#include <IOKit/IOService.h>
#include <IOKit/IODeviceMemory.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOWorkLoop.h>
#include <IOKit/IOTimerEventSource.h>
#include <kern/clock.h>
#include <kern/thread_call.h>
#include <sys/reboot.h>
#include "Scmi.h"
#include "PmicAdc.h"
using namespace pianothermal;

extern "C" {
void adreno830_dcvs_park(void);
int32_t adreno830_thermal_state(uint32_t *flags);
volatile int32_t piano_thermal_state;
int reboot_kernel(int howto, char *message);
}

namespace {
uint64_t nowUs(void *) {
    uint64_t ns;
    absolutetime_to_nanoseconds(mach_absolute_time(), &ns);
    return ns / 1000;
}
void delayUs(void *, uint32_t us) {
    if (us >= 1000) IOSleep((us+999)/1000);
    else IODelay(us);
}
struct Region {
    IOMemoryMap *map = nullptr;
    volatile uint32_t *base = nullptr;
    bool open(uint64_t pa, uint32_t bytes) {
        auto *mem = IODeviceMemory::withRange(pa, bytes);
        map = mem ? mem->map(kIOMapAnywhere | kIOMapInhibitCache) : nullptr;
        OSSafeReleaseNULL(mem);
        if (map) base = reinterpret_cast<volatile uint32_t *>(map->getVirtualAddress());
        return map;
    }
    uint32_t read(unsigned offset) const { return base[offset/4]; }
    void write(unsigned offset,uint32_t value) {
        base[offset/4]=value;
        __builtin_arm_dsb(0xf);
    }
    void close() { OSSafeReleaseNULL(map); base=nullptr; }
};
void halt(thread_call_param_t, thread_call_param_t) {
    static char reason[]="Critical TSENS temperature";
    reboot_kernel(RB_HALT,reason);
}
bool gpuCeiling(unsigned khz) {
    auto *matching = IOService::serviceMatching("PianoA830");
    auto *service = matching ? IOService::copyMatchingService(matching) : nullptr;
    OSSafeReleaseNULL(matching);
    if (!service) return false;
    auto ret = service->callPlatformFunction("piano-gpu-ceiling",false,
                           reinterpret_cast<void *>(uintptr_t(khz)),nullptr,nullptr,nullptr);
    service->release();
    return ret == kIOReturnSuccess;
}
}
class PianoThermal : public IOService {
    OSDeclareDefaultStructors(PianoThermal)
    Region tm[4], shm, mbox, spmi[4];
    adc::Adc adc;
    bool adcReady=false;
    scmi::Channel channel;
    scmi::Domain domains[2]{};
    int saved[2]={-1,-1}, applied[2]={-1,-1};
    unsigned active[3]{}, gpuKhz=0, xoStage=0;
    bool parked=false, halting=false, attached=false;
    uint64_t polls=0;
    IOWorkLoop *loop=nullptr;
    IOTimerEventSource *timer=nullptr;
    thread_call_t shutdownCall=nullptr;
    void initScmi();
    void initAdc();
    void scaleCpu(unsigned domain,unsigned pressure);
    void poll();
    void cleanup();
    static void tick(OSObject *owner,IOTimerEventSource *) { static_cast<PianoThermal *>(owner)->poll(); }
public:
    bool start(IOService *provider) override;
    void stop(IOService *provider) override;
};
OSDefineMetaClassAndStructors(PianoThermal,IOService)

void PianoThermal::initScmi() {
    if (!shm.open(scmi::kShmemTx,4096) || !mbox.open(scmi::kMboxTx,4096)) return;
    channel.io={this,
        [](void *p,uint32_t o){return static_cast<PianoThermal *>(p)->shm.read(o);},
        [](void *p,uint32_t o,uint32_t v){static_cast<PianoThermal *>(p)->shm.write(o,v);},
        [](void *p){static_cast<PianoThermal *>(p)->mbox.write(scmi::kDoorbell,1);},nowUs,delayUs};
    scmi::Protocol protocol{};
    int r=scmi::queryProtocol(channel,protocol);
    if (r) { IOLog("PianoThermal: SCMI protocol unavailable (%d)\n",r); return; }
    for (unsigned d=0; d<2 && d<protocol.domains; ++d) {
        r=scmi::describeDomain(channel,protocol.version,d,domains[d]);
        if (r) domains[d].count=0;
        IOLog("PianoThermal: SCMI domain %u levels %u status %d\n",d,domains[d].count,r);
    }
}

void PianoThermal::initAdc() {
    using namespace adc;
    if (!spmi[0].open(kSpmiCore,kCoreBytes) || !spmi[1].open(kSpmiCnfg,kCnfgBytes) ||
        !spmi[2].open(kSpmiObsv,kObsvBytes)) return;
    Io io={spmi, [](void *p,Win w,uint32_t o){return static_cast<Region *>(p)[unsigned(w)].read(o);},
          [](void *p,Win w,uint32_t o,uint32_t v){static_cast<Region *>(p)[unsigned(w)].write(o,v);},delayUs,nowUs};
    if (adc.find(io)!=Err::none ||
        !spmi[3].open(kSpmiChnls+uint64_t(kChnlStride)*adc.where.apid,kChnlBytes)) return;
    Survey survey;
    if (adc.survey(survey)!=Err::none) return;
    adc.enableWrites();
    adcReady=true;
}

void PianoThermal::scaleCpu(unsigned d,unsigned pressure) {
    auto &dom=domains[d];
    if (!dom.count || !dom.canSet || (!pressure && saved[d]<0)) return;
    if (pressure && saved[d]<0) {
        int index=-1;
        if (scmi::levelGet(channel,dom,d,index) || index<0) {
            IOLog("PianoThermal: cannot read domain %u level\n",d);
            return;
        }
        saved[d]=index;
    }
    int target=saved[d];
    if (pressure==2) target=0;
    if (pressure==1 && target>0) --target;
    if (target!=applied[d]) {
        int rc=scmi::levelSet(channel,dom,d,target);
        IOLog("PianoThermal: CPU domain %u request %u kHz status %d\n",d,dom.levels[target].khz,rc);
        if (rc) return;
        applied[d]=target;
    }
    if (!pressure) saved[d]=applied[d]=-1;
}

void PianoThermal::poll() {
    const bool log=!(polls++%60);
    bool critical=false;
    for (unsigned c=0; c<4; ++c) {
        if (!tm[c].base) continue;
        int peak=-2049;
        unsigned hottest=0, valid=0;
        for (unsigned s=0; s<erhai::tsens[c].count; ++s) {
            uint32_t raw=tm[c].read(0xa0+4*s);
            if (!(raw&(1u<<21))) continue;
            int temp=int(raw&0xfff);
            if (temp&0x800) temp-=4096;
            if (temp>peak) { peak=temp; hottest=s; }
            ++valid;
            if (temp>=erhai::critical) critical=true;
            if (s==0 || s>erhai::tsens[c].passiveLast) continue;
            int trip=c==2 ? erhai::gpuTrip : erhai::cpuTrip;
            int hyst=c==2 ? erhai::gpuHyst : erhai::cpuHyst;
            if (temp>=trip) active[c]|=1u<<s;
            if (temp<trip-hyst) active[c]&=~(1u<<s);
        }
        if (log || critical) {
            if (valid) IOLog("PianoThermal: TSENS%u peak s%u = %d deci-C (%u valid)\n",c,hottest,peak,valid);
            else IOLog("PianoThermal: TSENS%u no valid sensors\n",c);
        }
    }
    if (critical) {
        piano_thermal_state=3;
        adreno830_dcvs_park();
        if (!halting) {
            halting=true;
            IOLog("PianoThermal: critical trip, requesting halt\n");
            thread_call_enter(shutdownCall);
        }
        timer->setTimeoutMS(1000);
        return;
    }
    if (adcReady) {
        adc::Reading reading;
        auto err=adc.convert(adc::xo,reading);
        if (err==adc::Err::none) {
            int t=reading.milliC;
            if (t>=erhai::xoUpper) xoStage=2;
            else if (!xoStage && t>=erhai::xoPassive) xoStage=1;
            else if (t<erhai::xoClear) xoStage=0;
            if (log || t>=erhai::xoHot) IOLog("PianoThermal: XO %d mC stage %u\n",t,xoStage);
        } else if (log || adc.stopped!=adc::Err::none) {
            IOLog("PianoThermal: XO unavailable (%s)\n",adc::errName(err));
            if (adc.stopped!=adc::Err::none) adcReady=false;
        }
    }
    for (unsigned d=0; d<2; ++d) scaleCpu(d,active[d]?2:xoStage);
    unsigned cap=active[2]?erhai::lowestGpuKhz:(xoStage?erhai::xoGpuKhz:0);
    if (!parked && gpuKhz!=cap) {
        if (gpuCeiling(cap)) gpuKhz=cap;
        else if (cap) { adreno830_dcvs_park(); parked=true; }
    }
    piano_thermal_state=(active[0] || active[1] || active[2] || xoStage) ? 2 : 0;
    if (log) {
        uint32_t flags=0;
        int temperature=adreno830_thermal_state(&flags);
        IOLog("PianoThermal: GPU %d deci-C flags %#x; thermal state %d\n",temperature,flags,piano_thermal_state);
    }
    timer->setTimeoutMS(1000);
}

void PianoThermal::cleanup() {
    if (attached) {
        timer->cancelTimeout();
        loop->removeEventSource(timer);
        attached=false;
    }
    if (shutdownCall) {
        thread_call_cancel_wait(shutdownCall);
        thread_call_free(shutdownCall);
        shutdownCall=nullptr;
    }
    OSSafeReleaseNULL(timer);
    OSSafeReleaseNULL(loop);
    for (auto &r:tm) r.close();
    for (auto &r:spmi) r.close();
    shm.close(); mbox.close();
}

bool PianoThermal::start(IOService *provider) {
    if (!IOService::start(provider)) return false;
    for (unsigned c=0; c<4; ++c) {
        if (!tm[c].open(erhai::tsens[c].tm,4096))
            IOLog("PianoThermal: cannot map TSENS%u\n",c);
    }
    loop=IOWorkLoop::workLoop();
    timer=IOTimerEventSource::timerEventSource(this,tick);
    shutdownCall=thread_call_allocate(halt,nullptr);
    attached=loop && timer && loop->addEventSource(timer)==kIOReturnSuccess;
    if (!attached || !shutdownCall) { cleanup(); return false; }
    initScmi();
    initAdc();
    IOLog("PianoThermal: XO conversion %s\n",adcReady?"available":"unavailable");
    timer->setTimeoutMS(1);
    registerService();
    return true;
}
void PianoThermal::stop(IOService *provider) {
    if (attached) {
        timer->cancelTimeout();
        loop->removeEventSource(timer);
        attached=false;
    }
    for (unsigned d=0; d<2; ++d) scaleCpu(d,0);
    if (gpuKhz) gpuCeiling(0);
    cleanup();
    IOService::stop(provider);
}

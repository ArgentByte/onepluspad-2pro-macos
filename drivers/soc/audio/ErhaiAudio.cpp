// SPDX-License-Identifier: BSD-2-Clause-Patent
// The ADSP client owns the playback graph, output FIFO and DMA for this board.
// Portable AudioReach encoders, sequencing and completion tracking are from PianoAudio.
#include <IOKit/IOService.h>
#include <kern/thread.h>
#include "Hardware.h"
#include "AudioPcm.h"
#include "AudioSequence.h"
#include "PianoGpr.h"
#include "PianoAdspContract.h"
namespace {
using namespace erhai;
constexpr unsigned periodFrames=240, periodBytes=periodFrames*4*sizeof(int16_t), depth=4;
constexpr unsigned fifoFrames=16384, queueSize=40, slots=16;
static_assert(slots*periodBytes<=pcmBytes,"periods must fit their actual mapping");
IOService *service;
IOLock *lock;
PianoAdspChannel *channel;
struct Message { uint8_t bytes[GPR_MAX_PACKET]; unsigned size; };
Message queue[queueSize];
unsigned producer, consumer, queued, wr, rd, frames, volume=100;
int16_t fifo[fifoFrames][2];
bool up, lost, wakeup, requested, mute, available;
// This predicate is shared with a free worker function, not IOService's PM state.
bool gChannelRegistrationComplete;
ArSpeakerPlan plan;
ArSeq seq;
ArPump pump;
GprSpfProbe probe;
uint64_t commandDeadline, probeDeadline, healthDeadline;
unsigned generation, graphStarts, graphStops;
bool started, streaming, poisoned;

void wake() {
    wakeup=true;
    IOLockWakeup(lock,&wakeup,true);
}
void linkState(void *,int state) {
    IOLockLock(lock);
    bool changed=up!=bool(state);
    if(up && !state) lost=true;
    up=state; wake(); IOLockUnlock(lock);
    if(changed) IOLog("ErhaiAudio: adsp_apps link callback up=%d\n",state);
}
void receive(void *,const uint8_t *data,uint32_t size) {
    IOLockLock(lock);
    if(size>GPR_MAX_PACKET || queued==queueSize) lost=true;
    else {
        auto &m=queue[producer]; m.size=size; memcpy(m.bytes,data,size);
        producer=(producer+1)%queueSize; ++queued;
    }
    wake(); IOLockUnlock(lock);
}
void running(void *,int out,int) {
    IOLockLock(lock);
    requested=out;
    if(!out) { wr=rd=frames=0; }
    wake(); IOLockUnlock(lock);
}
unsigned play(void *,const int16_t *in,unsigned count) {
    IOLockLock(lock);
    unsigned n=requested && available ? (count<fifoFrames-frames?count:fifoFrames-frames) : 0;
    unsigned first=n<fifoFrames-wr?n:fifoFrames-wr;
    if(first) memcpy(fifo[wr],in,4*first);
    if(n>first) memcpy(fifo,in+first*2,4*(n-first));
    wr=(wr+n)%fifoFrames; frames+=n;
    IOLockUnlock(lock); return n;
}
void control(void *,int level,int muted) {
    IOLockLock(lock);
    if(level>=0) volume=level>100?100:level;
    if(muted>=0) mute=muted;
    IOLockUnlock(lock);
}
unsigned capture(void *,int16_t *,unsigned) { return 0; }
const PianoPcmTransport transport={"Erhai AudioReach",nullptr,periodFrames*depth,0,running,play,capture,control,nullptr};
void fill(unsigned slot) {
    auto *dst=static_cast<int16_t *>(pcmAt(slot*periodBytes));
    IOLockLock(lock);
    unsigned n=periodFrames<frames?periodFrames:frames;
    for(unsigned j=0;j<n;++j) {
        int left=mute?0:int(fifo[rd][0])*int(volume)/100;
        int right=mute?0:int(fifo[rd][1])*int(volume)/100;
        *dst++=left; *dst++=right; *dst++=left; *dst++=right;
        rd=(rd+1)%fifoFrames;
    }
    frames-=n; IOLockUnlock(lock);
    if(n<periodFrames) bzero(dst,(periodFrames-n)*8);
    dmaClean(pcmAt(slot*periodBytes),periodBytes);
}
void abortGraph(int error, bool disconnected) {
    if(!started) return;
    ar_seq_abort(&seq,error,disconnected);
    streaming=false;
}
void beginGraph() {
    if(!preparePlaybackHardware()) {
        poisoned=true;
        IOLog("ErhaiAudio: playback hardware preparation failed\n");
        return;
    }
    pump = {};
    ar_speaker_defaults(&plan);
    plan.buffer_phys=pcmIova;
    plan.buffer_bytes=pcmBytes;
    plan.amps_on=ampsOn; plan.amps_off=ampsOff;
    unsigned n; auto *steps=ar_speaker_steps(&n);
    ar_seq_init(&seq,steps,n,AR_PORT_APM,AR_PORT_PRM,0x1000+(generation++%255)*0x200,&plan);
    started=true; streaming=false;
}
void advance(uint64_t now,bool output) {
    uint8_t packet[GPR_MAX_PACKET];
    if(seq.state==ArSeqWaiting && now>=commandDeadline) ar_seq_timeout(&seq);
    if(seq.state==ArSeqUp && !output && (!streaming||!pump.in_flight)) {
        ar_seq_stop(&seq); streaming=false;
    }
    uint32_t n=ar_seq_next(&seq,packet,sizeof(packet));
    if(n) {
        if(piano_adsp_send(channel,packet,n)) ar_seq_timeout(&seq);
        commandDeadline=now+1000;
    }
    if(seq.state==ArSeqUp && !streaming && output) {
        uint64_t address;
        if(ar_dsp_address(pcmIova,plan.stream_id,&address) ||
           ar_pump_init(&pump,address,seq.handle,AR_PORT_DATA,slots,periodBytes,depth,500)) {
            abortGraph(ArSeqErrBuild,false); return;
        }
        streaming=true; healthDeadline=now;
        ++graphStarts;
        service->setProperty("PlaybackGraphStarts",graphStarts,32);
        IOLog("ErhaiAudio: speaker graph running, handle %#x, period %u frames, starts %u\n",
              seq.handle,periodFrames,graphStarts);
    }
    if(streaming) {
        while(output) {
            int slot=ar_pump_free_slot(&pump);
            if(slot<0) break;
            fill(slot);
            n=ar_pump_write(&pump,packet,sizeof(packet),uint32_t(now));
            if(!n || piano_adsp_send(channel,packet,n)) { abortGraph(ArSeqErrAnswer,false); return; }
        }
        if(ar_pump_check(&pump,uint32_t(now))) { abortGraph(ArSeqErrTimeout,false); return; }
        if(now>=healthDeadline) {
            healthDeadline=now+500;
            if(!ampsHealthy()) { abortGraph(ArSeqErrLocal,false); return; }
        }
    }
    if(seq.state==ArSeqDown || seq.state==ArSeqFailed) {
        // An uncertain DSP completion keeps both the mapping and its backing pinned.
        // A successful DSP UNMAP closes this graph's handle; the device still owns its SID domain.
        if(seq.state==ArSeqFailed || seq.undo_errors || seq.dsp_down || seq.timed_out_step>=0) {
            poisoned=true;
        } else {
            ++graphStops;
            service->setProperty("PlaybackGraphStops",graphStops,32);
            service->setProperty("PlaybackLastReturnedPeriods",pump.returned,32);
        }
        IOLog("ErhaiAudio: graph closed error %d step %s status %#x undo errors %u, returned periods %u, starts %u stops %u\n",
              seq.error,ar_seq_step_name(&seq,seq.failed_step),seq.error_status,seq.undo_errors,pump.returned,
              graphStarts,graphStops);
        started=streaming=false;
    }
}
void packet(const Message &m) {
    if(probe.state!=SpfReady) {
        const unsigned replies=probe.answers+probe.errors+probe.ignored;
        const int result=gpr_spf_receive(&probe,m.bytes,m.size);
        if(!replies || result==SpfIsReady) {
            GprPacket packet={};
            const int decoded=gpr_decode(m.bytes,m.size,&packet);
            IOLog("ErhaiAudio: SPF rx decode %d result %d opcode %#x token %u dst_port %#x status %#x\n",
                  decoded,result,packet.opcode,packet.token,packet.dst_port,probe.last_status);
        }
        return;
    }
    if(!started) return;
    ar_seq_receive(&seq,m.bytes,m.size);
    if(streaming) {
        ArAnswer response={};
        if(ar_parse(m.bytes,m.size,&response)==ArWriteDone && ar_pump_done(&pump,&response)<0)
            abortGraph(ArSeqErrAnswer,false);
    }
}
void worker(void *,wait_result_t) {
    service->setProperty("PlaybackStartupPhase","waiting for channel registration");
    IOLog("ErhaiAudio: playback worker entered\n");
    IOLockLock(lock);
    while (!gChannelRegistrationComplete)
        IOLockSleep(lock,&gChannelRegistrationComplete,THREAD_UNINT);
    bool registered = channel != nullptr;
    IOLockUnlock(lock);
    IOLog("ErhaiAudio: initialization gate released, channel registered=%d\n",registered);
    if (!registered) {
        IOLockFree(lock);
        lock = nullptr;
        return;
    }
    service->setProperty("PlaybackStartupPhase","waiting for channel up");
    gpr_spf_init(&probe,GPR_PORT_APM,32);
    bool prepared=false;
    uint64_t dspCheck=0;
    for(;;) {
        Message m;
        bool has,link,error,output;
        IOLockLock(lock);
        has=queued; link=up; error=lost; output=requested;
        if(has) { m=queue[consumer]; consumer=(consumer+1)%queueSize; --queued; }
        IOLockUnlock(lock);
        if(error) {
            if(started) abortGraph(ArSeqErrDspDown,!link);
            poisoned=true;
        }
        if(has) packet(m);
        const uint64_t now=nowMs();
        if(!poisoned && link && now>=dspCheck) {
            PianoAdspHealth health={};
            if(!dspCheck) {
                service->setProperty("PlaybackStartupPhase","checking ADSP health");
                IOLog("ErhaiAudio: worker observed channel up\n");
            }
            piano_adsp_health(&health);
            dspCheck=now+100;
            if(health.fatal || health.fatal_reports) {
                IOLog("ErhaiAudio: stopping on ADSP fatal report %u\n",health.fatal_reports);
                poisoned=true;
                if(started) abortGraph(ArSeqErrDspDown,true);
            }
        }
        if(!poisoned && link && probe.state!=SpfReady && now>=probeDeadline) {
            if(probe.state==SpfWaiting) gpr_spf_timeout(&probe);
            uint8_t message[GPR_HEADER_BYTES];
            unsigned bytes=gpr_spf_next(&probe,message);
            if(bytes) {
                if(probe.queries==1)
                    service->setProperty("PlaybackStartupPhase","queuing first SPF query");
                const int result=piano_adsp_send(channel,message,bytes);
                if(probe.queries==1) {
                    IOLog("ErhaiAudio: first SPF enqueue rc %d token %u port %#x bytes %u\n",result,probe.token,probe.port,bytes);
                    service->setProperty("PlaybackFirstSpfEnqueueResult",uint64_t(uint32_t(result)),32);
                    service->setProperty("PlaybackStartupPhase",result?"SPF enqueue refused":"waiting for SPF reply");
                }
                if(result) gpr_spf_timeout(&probe);
                probeDeadline=now+500;
            } else if(probe.state==SpfGaveUp) {
                poisoned=true;
                service->setProperty("PlaybackStartupPhase","SPF unavailable");
                IOLog("ErhaiAudio: SPF unavailable, queries %u replies %u errors %u timeouts %u ignored %u last %#x\n",
                      probe.queries,probe.answers,probe.errors,probe.timeouts,probe.ignored,probe.last_status);
            }
        }
        if(!poisoned && !prepared && probe.state==SpfReady) {
            service->setProperty("PlaybackStartupPhase","probing amplifiers");
            prepared=ampsProbe();
            service->setProperty("PlaybackStartupPhase",prepared?"ready":"amplifier probe failed");
            if(prepared) {
                IOLockLock(lock); available=true; IOLockUnlock(lock);
                service->setProperty("PlaybackTransportReady",kOSBooleanTrue);
                service->registerService();
                IOLog("ErhaiAudio: AudioReach playback transport ready\n");
            } else poisoned=true;
        }
        if(prepared && !poisoned && output && !started) beginGraph();
        if(started) advance(now,output && !poisoned);
        if(poisoned && !started) {
            IOLockLock(lock); available=false; IOLockUnlock(lock);
            service->setProperty("PlaybackTransportReady",kOSBooleanFalse);
            IOLog("ErhaiAudio: playback offline\n");
            return;
        }
        IOLockLock(lock);
        // A new CoreAudio start may already be pending when the previous graph's last UNMAP/close replied.
        if(!wakeup && !queued && !(available && requested && !started)) {
            if(started || (link && !prepared)) {
                uint64_t deadline;
                clock_interval_to_deadline(started?10:100,kMillisecondScale,&deadline);
                IOLockSleepDeadline(lock,&wakeup,deadline,THREAD_UNINT);
            } else IOLockSleep(lock,&wakeup,THREAD_UNINT);
        }
        wakeup=false; IOLockUnlock(lock);
    }
}
}
extern "C" const PianoPcmTransport *piano_pcm_dsp() {
    if(!lock) return nullptr;
    IOLockLock(lock); bool ready=available; IOLockUnlock(lock);
    return ready?&transport:nullptr;
}
class ErhaiAudio : public IOService {
    OSDeclareDefaultStructors(ErhaiAudio);
public:
    bool start(IOService *provider) override {
        if(!IOService::start(provider)||service) return false;
        lock=IOLockAlloc(); if(!lock) return false;
        static const PianoAdspClient client={linkState,receive};
        service=this;
        setProperty("PlaybackStartupPhase","starting worker");
        thread_t th=THREAD_NULL;
        if(kernel_thread_start(worker,nullptr,&th)!=KERN_SUCCESS) {
            service=nullptr; IOLockFree(lock); lock=nullptr;
            return false;
        }
        thread_deallocate(th);
        // The contract may notify synchronously and retains registered clients for the boot.
        PianoAdspChannel *registered=piano_adsp_channel("adsp_apps",GPR_MAX_PACKET,20,0,&client,nullptr);
        if(registered) retain();
        IOLockLock(lock);
        channel=registered; gChannelRegistrationComplete=true;
        IOLockWakeup(lock,&gChannelRegistrationComplete,true);
        IOLockUnlock(lock);
        if(!registered) return false;
        return true;
    }
};
OSDefineMetaClassAndStructors(ErhaiAudio,IOService)

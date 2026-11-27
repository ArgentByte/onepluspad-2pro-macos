// SPDX-License-Identifier: BSD-2-Clause-Patent
// Uses the pinned upstream A830PowerFakes.h register/scheduler model.
#include "A830PowerFakes.h"
#include "A830Profile.h"
#include "erhai/ErhaiGpuInputs.h"
#include "ErhaiGpuPolicy.h"

static const Adreno830Level bins[][16] = {PIANO_GPU_BIN0_LEVELS, PIANO_GPU_BIN1_LEVELS,
    PIANO_GPU_BIN2_LEVELS, PIANO_GPU_BIN3_LEVELS, PIANO_GPU_BIN4_LEVELS, PIANO_GPU_BIN5_LEVELS};
static const unsigned counts[] = {PIANO_GPU_BIN0_COUNT, PIANO_GPU_BIN1_COUNT, PIANO_GPU_BIN2_COUNT,
    PIANO_GPU_BIN3_COUNT, PIANO_GPU_BIN4_COUNT, PIANO_GPU_BIN5_COUNT};
static uint32_t temperature = 450;
static uint32_t tsens(void *, uint32_t) { return temperature | (1u << 21); }

int main()
{
    for (unsigned bin=0; bin<6; ++bin) {
        resetAll();
        adreno830_profile_value=A830ProfileAnnibale;
        A830PowerState power;
        A830Recovery recovery;
        A830Dcvs dcvs;
        gQueuePower=&power;
        CHECK(power.init(A830PowerConfig{},gIo,gPowerEnv,gPowerOps)==kIOReturnSuccess);
        CHECK(recovery.init(A830RecoveryConfig{},gIo,gPowerEnv,gPowerOps,gRecoveryOps,&power)==kIOReturnSuccess);
        power.start(1,2);
        A830DcvsConfig c;
        c.acd=true;c.sustainKhz=0;c.initialLevel=1;c.initialBus=2;
        c.annibaleHotDeci=ERHAI_GPU_PASSIVE_MC/100;
        c.annibaleCoolDeci=(ERHAI_GPU_PASSIVE_MC-ERHAI_GPU_HYSTERESIS_MC)/100;
        const A830DcvsTable table={bins[bin],uint8_t(counts[bin]),kDdr,12};
        const Sm8750TsensIo sensors={nullptr,tsens};
        temperature=450;
        CHECK(dcvs.init(c,table,gIo,gPowerEnv,gDcvsOps,&power,&recovery,&sensors)==kIOReturnSuccess);
        CHECK(dcvs.start()==kIOReturnSuccess);
        const auto step=[&] {
            gEnv.now+=16000000;
            gHw.busyTicks+=uint64_t(A830_XO_HZ)*16/1000;
            dcvs.noteSubmit();++gOps.lastSubmitted;gOps.retired=gOps.lastSubmitted;
            dcvs.serviceTick(gEnv.now);
        };
        for(unsigned i=0;i<20;++i)step();
        CHECK(dcvs.khz(dcvs.ceiling())==bins[bin][counts[bin]-1].khz);
        CHECK(dcvs.khz(dcvs.level())==bins[bin][counts[bin]-1].khz);
        dcvs.setAcd(false);
        CHECK(dcvs.khz(dcvs.ceiling())==342000);
        dcvs.setAcd(true);
        temperature=1050;step();
        CHECK(dcvs.ceiling()==1);
        temperature=1010;step();CHECK(dcvs.ceiling()==1);
        temperature=990;step();CHECK(dcvs.ceiling()==counts[bin]);
    }
    std::printf("PASS: all six board OPP maxima, ACD dependency fallback, 105/100 C protection\n");
}

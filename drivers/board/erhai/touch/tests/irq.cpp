// SPDX-License-Identifier: BSD-2-Clause-Patent
#include <PianoIrq.h>
#include <cassert>
int main() {
    using namespace pianoirq;
    using namespace pianoirq::tlmm;
    static_assert(intid(kSpiTlmmSummary)==240);
    static_assert(!reserved(162));
    const auto masked=intrCfg(0xffffffff,Trigger::falling,false);
    const auto armed=intrCfg(masked,Trigger::falling,true);
    assert(targetsKpss(armed));
    assert(((armed>>kCfgDetectShift)&3)==2);
    assert((armed&kCfgPolarity) && (armed&kCfgRawStatus));
    assert(!(armed&kCfgWakeupEnable));
    assert((armed ^ masked)==kCfgEnable);
    assert(intrCfg(armed,Trigger::falling,false)==masked);
}

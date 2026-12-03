// SPDX-License-Identifier: BSD-2-Clause-Patent
#pragma once
#include "BatteryWire.h"
#include "ChargeContract.h"
namespace erhaipower {
// What the charge model knows: its full decision, the enable the firmware
// took, and the raised input when it is in use.
struct ChargeView {
    bool supervised = false, full = false, enabled = true, raised = false;
    uint32_t mv = 0, ma = 0;
    // Once the model has decided on the USB fields its view of the source
    // stands: online through a pump source's reset (VBUS gone for about a
    // second) until 3 s without power, and charging while it holds.
    bool modelKnown = false, online = false, holding = false;
    // The charge pumps hold the input (a SUPERVOOC or a PPS session): the
    // firmware's charge status does not see their charge. What they draw,
    // 0 before they deliver, and the adapter's rating (a SUPERVOOC model's,
    // or the PPS APDO's highest voltage times the source limit), 0 when not
    // known.
    bool pump = false;
    uint32_t pumpMv = 0, pumpMa = 0, pumpW = 0;
};
struct PowerValues {
    int64_t percent, fullMah, designMah, rawMah, voltageMv;
    int amperageMa;
    bool valid, online, charging, full, contractKnown;
    unsigned toEmpty, toFull, remaining;
    uint32_t mv, ma, watts;
};
inline unsigned minutes(int64_t mah, int64_t ma) {
    if (mah <= 0 || ma <= 0) return 65535;
    const int64_t m = mah * 60 / ma;
    return m > 65534 ? 65534 : unsigned(m);
}
inline PowerValues mapPower(const PbmState &b, const PianoChargeContract &c, const ChargeView &view, uint64_t now) {
    const int32_t *v = b.value;
    PowerValues p = {};
    p.percent = (int64_t(v[PbmCapacity]) + 50) / 100;
    p.fullMah = v[PbmFull] / 1000; p.designMah = v[PbmDesign] / 1000;
    p.rawMah = v[PbmChargeCounter] / 1000; p.voltageMv = v[PbmVoltage] / 1000;
    p.valid = p.percent >= 0 && p.percent <= 100 && p.fullMah >= 4000 && p.fullMah <= 20000 &&
        p.designMah >= 4000 && p.designMah <= 20000 && p.rawMah >= 0 &&
        p.rawMah <= p.fullMah + p.fullMah / 20 && p.voltageMv >= 2500 && p.voltageMv <= 5000;
    p.online = view.modelKnown ? view.online : v[PbmUsbOnline] != 0;
    p.amperageMa = int(-int64_t(v[PbmCurrent]) / 1000);
    p.full = p.online && (view.supervised ? view.full : v[PbmStatus] == 4 || p.percent >= 100);
    p.charging = p.online && !p.full && view.enabled && (view.holding ||
        (-int64_t(v[PbmCurrent]) > 0 && (view.supervised || view.pump || v[PbmStatus] == 1)));
    p.toEmpty = p.amperageMa < 0 ? minutes(p.rawMah, -int64_t(p.amperageMa)) : 65535;
    p.toFull = p.charging && p.fullMah > p.rawMah ? minutes(p.fullMah - p.rawMah, p.amperageMa) : 65535;
    p.remaining = p.charging ? p.toFull : !p.online ? p.toEmpty : 65535;
    p.contractKnown = p.online && piano_contract_fresh(&c, now);
    if (p.online && view.pump && view.pumpMv && view.pumpMa) {
        p.mv = view.pumpMv; p.ma = view.pumpMa;
        p.watts = view.pumpW ? view.pumpW : (uint64_t(p.mv) * p.ma + 500000ULL) / 1000000ULL;
    } else if (p.online && view.raised) {
        p.mv = view.mv; p.ma = view.ma;
        p.watts = (uint64_t(p.mv) * p.ma + 500000ULL) / 1000000ULL;
    } else if (p.online) {
        p.mv = p.contractKnown && c.mv > 0 ? c.mv : v[PbmUsbVoltage] >= 3500000 ? v[PbmUsbVoltage] / 1000 : 5000;
        p.ma = p.contractKnown && c.ma > 0 ? c.ma : v[PbmUsbCurrentMax] > 0 ? v[PbmUsbCurrentMax] / 1000 :
            v[PbmUsbInputLimit] > 0 ? v[PbmUsbInputLimit] / 1000 : 500;
        p.watts = (uint64_t(p.mv) * p.ma + 500000ULL) / 1000000ULL;
    }
    return p;
}
}

// SPDX-License-Identifier: BSD-2-Clause-Patent
// The charger firmware settings the AP drives, and the only place that
// decides which one is written next. A write succeeds when the firmware
// answers it with result 0 (qcom_battmgr.c set_property at
// yzddmr6/linux-sm8750@923afcd8b90b); readback is telemetry only, except
// that a CHG_EN or FCC readback that disagrees makes the value unknown.
#pragma once
#include <stdint.h>

namespace erhaipower {
enum Lever : uint8_t { ChgEn, Fv, Fcc, FullPara, SetFull, Icl, Pdo, Aicl, LeverCount };

// Battery manager opcodes 0x31 (battery) and 0x33 (USB) and property numbers
// of the OPLUS charger firmware (oplus_hal_adsp.h).
struct LeverAddress { uint8_t opcode, property; };
constexpr LeverAddress leverAddress[LeverCount] = {
    {0x31, 24},  // BATT_CHG_EN, 0 or 1
    {0x31, 8},   // BATT_VOLT_MAX, float voltage, mV
    {0x31, 10},  // BATT_CHG_CTRL_LIM, battery charge current, uA
    {0x31, 48},  // BATT_FULL_PARA, gauge hint: temperature region and FFC stage
    {0x31, 64},  // BATT_SET_FULL, gauge hint: the AP's full decision, 0 or 1
    {0x33, 5},   // USB_INPUT_CURR_LIMIT, uA
    {0x31, 25},  // BATT_SET_PDO, fixed PDO voltage, mV
    {0x33, 67},  // USB_SET_RERUN_AICL, value 0
};

struct Write { bool valid = false; Lever lever = ChgEn; uint32_t value = 0; };

struct Want { bool on = false; uint32_t value = 0; };

// What one decision wants. The cell group applies in the order of
// qcom_battmgr_buck_apply: the output off first when it must be, FV, FCC,
// the gauge hints, the final enable. The input group: ICL, PDO, AICL.
struct Plan {
    bool disableFirst = false;
    Want fv, fcc, fullPara, setFull, enable;
    Want icl, pdo;
    bool aicl = false;
};

struct Levers {
    // A refused or lost write is tried again after one cell period; until
    // then the levers after it go first. (A refusal triggers a refresh at
    // once, so without this it would be a tight loop.)
    static constexpr uint64_t retryMs = 4000;

    struct Applied { bool known = false; uint32_t value = 0; } applied[LeverCount];
    uint64_t retryAt[LeverCount] = {};
    bool inFlight = false;
    Write pending;

    bool same(Lever l, uint32_t v) const { return applied[l].known && applied[l].value == v; }
    void forget() { for (Applied &a : applied) a = {}; inFlight = false; }

    // The final enable only once FV and FCC hold what this plan wants.
    bool enable(const Plan &p) const {
        return p.enable.value && (!p.fv.on || same(Fv, p.fv.value)) && (!p.fcc.on || same(Fcc, p.fcc.value));
    }
    // The actuators hold the plan (the gauge hints are not waited for).
    bool cellDone(const Plan &p) const {
        return (!p.fv.on || same(Fv, p.fv.value)) && (!p.fcc.on || same(Fcc, p.fcc.value)) &&
            (!p.enable.on || same(ChgEn, enable(p)));
    }

    Write next(const Plan &p, uint64_t now) const {
        auto ready = [&](Lever l) { return now >= retryAt[l]; };
        auto due = [&](Lever l, const Want &w) { return w.on && !same(l, w.value) && ready(l); };
        // Cell group. Nothing in it moves before the output is off when it must be.
        if (!p.disableFirst || same(ChgEn, 0)) {
            const struct { Lever lever; const Want &want; } order[] = {
                {Fv, p.fv}, {Fcc, p.fcc}, {FullPara, p.fullPara}, {SetFull, p.setFull},
            };
            for (const auto &o : order)
                if (due(o.lever, o.want)) return {true, o.lever, o.want.value};
            if (p.enable.on && !same(ChgEn, enable(p)) && ready(ChgEn)) return {true, ChgEn, enable(p)};
        } else if (ready(ChgEn)) {
            return {true, ChgEn, 0};
        }
        // Input group. A raised voltage only after its input limit is in place.
        if (due(Icl, p.icl)) return {true, Icl, p.icl.value};
        if (due(Pdo, p.pdo) && (p.pdo.value <= 5000 || !p.icl.on || same(Icl, p.icl.value)))
            return {true, Pdo, p.pdo.value};
        // Rerunning AICL is an action, not a level: it is never cached.
        if (p.aicl && ready(Aicl)) return {true, Aicl, 0};
        return {};
    }
};
}

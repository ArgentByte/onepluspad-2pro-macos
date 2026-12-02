// SPDX-License-Identifier: BSD-2-Clause-Patent
// The input side: which source path to use and what it wants from the
// input-current limit, the fixed PDO and AICL. Paths are listed from the
// highest power down; a path that fails drops to the next one. The values
// follow the fixed-PDO path of qcom_battmgr.c (pd_update/pd_stop) at
// yzddmr6/linux-sm8750@923afcd8b90b.
#pragma once
#include "ChargeFacts.h"
#include "ChargeLevers.h"

namespace erhaipower {
struct Supply {
    enum Path : uint8_t { Base, Fixed9 };
    // Why the raised path is not in use, for telemetry.
    enum Reason : uint8_t { InUse, Offline, NotPd, NoSourceList, NoFixedObject, BackingOff, CellGate, NoInputLimit };
    static constexpr uint32_t standbyUA = 500000;     // USB PD pSnkStdby, 2.5 W at 5 V
    static constexpr uint32_t risenUV = 7500000, maxUV = 11000000;
    static constexpr uint32_t defaultMv = 5000;
    static constexpr uint64_t configMs = 15000;       // oplus_wired_pd_config_work's wait
    static constexpr uint64_t backoffMaxMs = 480000;

    Path path = Base;
    Reason reason = Offline;
    uint32_t lockedUA = 0;            // the fixed PDO current taken at entry, board-capped
    uint32_t iclSaved = 0;            // the input limit found before the first write
    bool iclTouched = false, pdoTouched = false, aiclDone = false;
    uint64_t pdoTakenAt = 0;          // when the 9 V request was known applied, 0 not yet
    uint64_t backoffUntil = 0, backoffMs = 0;
    bool capsKnown = false;
    uint32_t caps = 0, adapter = ~0u;

    static bool risen(const Facts &f) { return f.usb.vbusUV >= risenUV && f.usb.vbusUV < maxUV; }
    uint32_t standby() const { return lockedUA && lockedUA < standbyUA ? lockedUA : standbyUA; }

    void leave() { path = Base; pdoTakenAt = 0; aiclDone = false; }
    void fail(uint64_t now) {
        leave();
        backoffMs = backoffMs ? (backoffMs * 2 < backoffMaxMs ? backoffMs * 2 : backoffMaxMs) : configMs;
        backoffUntil = now + backoffMs;
    }
    // Removal ends the attachment. The ICL vote is restored once more while
    // offline before it is forgotten: the firmware keeps it across a removal.
    void unplug() {
        leave();
        lockedUA = 0; backoffMs = backoffUntil = 0;
        capsKnown = false; adapter = ~0u;
    }

    // allowed: the cell supervisor and the driver permit a raised input.
    void update(const Facts &f, const Source &s, bool allowed, uint32_t boardMaxUA, uint64_t now) {
        if (s.listed) {
            uint32_t sig = 2166136261u;
            for (unsigned i = 0; i < f.port.pdos; ++i) sig = (sig ^ f.port.pdo[i]) * 16777619u;
            if (capsKnown && sig != caps) backoffMs = backoffUntil = 0;
            caps = sig; capsKnown = true;
        }
        if (f.usb.adapterType != adapter) { adapter = f.usb.adapterType; aiclDone = false; }
        if (path == Fixed9) {
            // A stale or incomplete port snapshot is not evidence against PD;
            // only a fresh one that says so, or a list without this object, is.
            const bool gone = s.portKnown && (!s.pd || (s.listed && !s.fixedUA));
            if (!allowed || gone) leave();
            else if (f.usb.vbusUV >= maxUV || (pdoTakenAt && !risen(f) && now >= pdoTakenAt + configMs)) fail(now);
            else if (risen(f)) backoffMs = backoffUntil = 0;
        } else if (allowed && s.fixedUA && now >= backoffUntil && f.usb.iclUA) {
            path = Fixed9;
            lockedUA = s.fixedUA < boardMaxUA ? s.fixedUA : boardMaxUA;
            pdoTakenAt = 0;
            if (!iclTouched) { iclSaved = f.usb.iclUA; iclTouched = true; }
            pdoTouched = true;
        }
        reason = !s.online ? Offline : path == Fixed9 ? InUse : !allowed ? CellGate :
            !s.portKnown ? NoSourceList : !s.pd ? NotPd : !s.fixedUA ? NoFixedObject :
            now < backoffUntil ? BackingOff : NoInputLimit;
    }

    // The input levers this path wants. Lowering to 5 V reverses raising:
    // ICL to standby, 5 V, and the saved ICL once VBUS is below 7.5 V.
    void plan(const Facts &f, const Source &s, uint32_t fixedMv, Plan &p) const {
        if (!s.online) {
            if (pdoTouched) p.pdo = {true, defaultMv};
            if (iclTouched) p.icl = {true, iclSaved};
            return;
        }
        if (path == Fixed9) {
            p.icl = {true, risen(f) ? lockedUA : standby()};
            p.pdo = {true, fixedMv};
            return;
        }
        if (pdoTouched) p.pdo = {true, defaultMv};
        if (iclTouched) p.icl = {true, pdoTouched ? standby() : iclSaved};
        // Let the PMIC find what a weak non-PD port can carry, once per
        // attachment and adapter type, after APSD has named the type.
        p.aicl = !aiclDone && f.usb.adapterType && (s.computerPort || (s.portKnown && !s.pd));
    }

    // After the levers moved: a finished return to 5 V releases the votes.
    void settle(const Facts &f, const Source &s, const Levers &l, uint32_t fixedMv, uint64_t now) {
        if (!s.online) return;
        if (path == Fixed9) {
            if (!pdoTakenAt && l.same(Pdo, fixedMv)) pdoTakenAt = now;
            return;
        }
        if (pdoTouched && l.same(Pdo, defaultMv) && f.usb.vbusUV < risenUV) pdoTouched = false;
        if (iclTouched && !pdoTouched && l.same(Icl, iclSaved)) iclTouched = false;
    }
};
}

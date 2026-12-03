// SPDX-License-Identifier: BSD-2-Clause-Patent
// The input side: which source path to use and what it wants from the
// input-current limit, the fixed PDO and AICL. Paths are listed from the
// highest power down; a path that fails drops to the next one. The values
// follow the fixed-PDO path and the serial (SUPERVOOC) path of qcom_battmgr.c
// (pd_update, pd_stop, serial_buck, serial_icl, retry_routes) at
// yzddmr6/linux-sm8750@923afcd8b90b.
#pragma once
#include "ChargeFacts.h"
#include "ChargeLevers.h"

namespace erhaipower {
// The charge pump path's state for one attachment.
struct PumpRoute {
    static constexpr uint64_t retryMs = 30000;        // first retry after a failed session, doubled up to 480 s
    static constexpr unsigned retryMaxShift = 4;
    static constexpr uint64_t reserveMs = 15000;      // a retry from 9 V waits this long for 5 V
    static constexpr uint32_t idleMinUV = 4000000, idleMaxUV = 5500000;
    static constexpr uint64_t resetMs = 3000;         // a SUPERVOOC reset is not a removal within this
    static constexpr uint32_t presentUV = 2500000;    // ... nor later with VBUS above this
    // A withdrawn session that has not reported closed within this is taken
    // as closed: the pumps' own 1 s watchdog has stopped them by then.
    static constexpr uint64_t closeMs = 3000;
    // An opened session that has not answered within this counts as failed.
    static constexpr uint64_t openMs = 3000;
    // The firmware reports an unknown type until BC1.2 detection on D+/D- is
    // over: its data contact timeout is 900 ms at most, then primary and
    // secondary detection. 2 s leaves margin, so the pump never takes D+/D-
    // from a port still being detected.
    static constexpr uint64_t guessMs = 2000;

    bool open = false;                // a session is open
    bool closing = false;             // withdrawn, not reported closed yet: the pump still owns the input
    uint64_t openedAt = 0, closingAt = 0;
    uint32_t openSeq = 0;             // PumpWant::sequence of this session's open
    bool acked = false;               // a report made with this session open was seen
    bool resulted = false;            // this session's result was taken
    bool evidence = false;            // the source answered SVOOC during this attachment
    bool blocked = false;             // a protection ended the pump path until removal
    bool backoff = false;
    unsigned failures = 0;
    uint64_t retryAt = 0;
    // Retries from a working fixed 9 V contract, in slots after it became
    // stable (30, 120, 480 s); without a quota for a route that delivered.
    bool missing = false, once = false, restore = false, delivered = false;
    unsigned attempts = 0, recovery = 0;
    uint64_t next = 0;
    bool stableSeen = false;
    uint64_t stableSince = 0;
    bool reserved = false;            // a retry tears the fixed contract down
    uint64_t reserveUntil = 0;
    // The buck tail after a normal end, until a recharge or a removal.
    bool tail = false, tailServed = false;
    bool tailOff = false;             // the buck output off was acknowledged after it
    uint64_t tailAt = 0;
    uint32_t detected = ~0u;          // the adapter type a failure count belongs to
    uint64_t detectedAt = 0;
    bool guessTried = false;          // the one try at a guessed source was made

    void fail(uint64_t now) {
        const unsigned shift = failures < retryMaxShift ? failures : retryMaxShift;
        backoff = true;
        failures = shift + 1;
        retryAt = now + (retryMs << shift);
    }
    void deliveredNow(uint64_t now) {
        delivered = true; recovery = 0; next = now + retryMs;
    }
    // qcom_battmgr_retry_slot.
    bool slot(uint64_t now) {
        static const uint64_t slots[] = {30000, 120000, 480000};
        if (delivered) {
            if (!restore && now < next) return false;
            next = now + slots[recovery];
            if (recovery + 1 < 3) recovery++;
            return true;
        }
        if (attempts >= 3) return false;
        const uint64_t due = attempts ? next : stableSince + slots[0];
        if (now < due) return false;
        const unsigned at = attempts++;
        if (attempts < 3) next = now + slots[at + 1] - slots[at];
        return true;
    }
};

struct Supply {
    // Telemetry values: Pump is the top of the table, then Fixed9, then Base.
    enum Path : uint8_t { Base, Fixed9, Pump };
    // Why the best path is not in use, for telemetry.
    enum Reason : uint8_t { InUse, Offline, NotPd, NoSourceList, NoFixedObject, BackingOff, CellGate, NoInputLimit,
                            PumpDeclined, PumpBackoff, PumpBlocked, PumpFaulted, PumpDone };
    static constexpr uint32_t standbyUA = 500000;     // USB PD pSnkStdby, 2.5 W at 5 V
    static constexpr uint32_t risenUV = 7500000, maxUV = 11000000;
    static constexpr uint32_t defaultMv = 5000;
    static constexpr uint64_t configMs = 15000;       // oplus_wired_pd_config_work's wait
    static constexpr uint64_t backoffMaxMs = 480000;
    // The firmware maps a suspended buck input to ICL 0 and its release to
    // all ones; after a 0 an ordinary limit is ignored until the release.
    static constexpr uint32_t suspendUA = 0, releaseUA = 0xffffffffu;

    Path path = Base;
    Reason reason = Offline;
    uint32_t lockedUA = 0;            // the fixed PDO current taken at entry, board-capped
    uint32_t iclSaved = 0;            // the input limit found before the first write
    bool iclTouched = false, pdoTouched = false, aiclDone = false;
    uint64_t pdoTakenAt = 0;          // when the 9 V request was known applied, 0 not yet
    uint64_t backoffUntil = 0, backoffMs = 0;
    bool capsKnown = false;
    uint32_t caps = 0, adapter = ~0u;
    // Input votes of the pump path. They outlive a removal like the other
    // ICL votes and are released once while offline.
    bool suspended = false;           // the buck input may be suspended (ICL 0)
    bool vote = false;                // the 5 V vote for a known pump source
    PumpRoute pump;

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
        pump = {};
    }

    // allowed: the cell supervisor and the driver permit a raised input;
    // hold: the pump path keeps the input at 5 V for now.
    void update(const Facts &f, const Source &s, bool allowed, uint32_t boardMaxUA, uint64_t now, bool hold = false) {
        if (s.listed) {
            uint32_t sig = 2166136261u;
            for (unsigned i = 0; i < f.port.pdos; ++i) sig = (sig ^ f.port.pdo[i]) * 16777619u;
            if (capsKnown && sig != caps) backoffMs = backoffUntil = 0;
            caps = sig; capsKnown = true;
        }
        if (f.usb.adapterType != adapter) { adapter = f.usb.adapterType; aiclDone = false; }
        if (path == Pump) { reason = InUse; return; }
        if (path == Fixed9) {
            // A stale or incomplete port snapshot is not evidence against PD;
            // only a fresh one that says so, or a list without this object, is.
            const bool gone = s.portKnown && (!s.pd || (s.listed && !s.fixedUA));
            if (!allowed || gone) leave();
            else if (f.usb.vbusUV >= maxUV || (pdoTakenAt && !risen(f) && now >= pdoTakenAt + configMs)) fail(now);
            else if (risen(f)) backoffMs = backoffUntil = 0;
        } else if (allowed && !hold && !suspended && s.fixedUA && now >= backoffUntil && f.usb.iclUA) {
            path = Fixed9;
            lockedUA = s.fixedUA < boardMaxUA ? s.fixedUA : boardMaxUA;
            pdoTakenAt = 0;
            // The 5 V pump-source vote is released, not restored, on the way back.
            if (!iclTouched) { iclSaved = vote ? releaseUA : f.usb.iclUA; iclTouched = true; }
            vote = false;
            pdoTouched = true;
        }
        reason = !s.online ? Offline : path == Fixed9 ? InUse : !allowed ? CellGate :
            !s.portKnown ? NoSourceList : !s.pd ? NotPd : !s.fixedUA ? NoFixedObject :
            now < backoffUntil ? BackingOff : NoInputLimit;
    }

    // A known pump source at 5 V gets the board's 10 W vote and an AICL
    // rerun: back from the pump it may be classified as a computer port.
    bool serialVote(const Facts &f) const {
        return path == Base && !iclTouched && !suspended && pump.evidence &&
            f.usb.vbusUV >= PumpRoute::idleMinUV && f.usb.vbusUV <= PumpRoute::idleMaxUV;
    }

    // The input levers this path wants. Lowering to 5 V reverses raising:
    // ICL to standby, 5 V, and the saved ICL once VBUS is below 7.5 V.
    // buckOff: the buck input is suspended for the pump session, or stays so
    // while the session closes; pumpSourceUA: the board's input limit for a
    // pump source at 5 V.
    void plan(const Facts &f, const Source &s, uint32_t fixedMv, Plan &p, bool buckOff = false,
              uint32_t pumpSourceUA = 0) const {
        if (!s.online) {
            if (pdoTouched) p.pdo = {true, defaultMv};
            if (iclTouched) p.icl = {true, iclSaved};
            else if (suspended || vote) p.icl = {true, releaseUA};
            return;
        }
        // Nothing else moves on the input while the pump holds it or until
        // a suspended buck input is released.
        if (buckOff) { p.icl = {true, suspendUA}; return; }
        if (suspended) { p.icl = {true, releaseUA}; return; }
        if (path == Pump) return;
        if (path == Fixed9) {
            p.icl = {true, risen(f) ? lockedUA : standby()};
            p.pdo = {true, fixedMv};
            return;
        }
        if (pdoTouched) p.pdo = {true, defaultMv};
        if (iclTouched) p.icl = {true, pdoTouched ? standby() : iclSaved};
        else if (serialVote(f)) p.icl = {true, pumpSourceUA};
        else if (vote && !pump.evidence) p.icl = {true, releaseUA};    // left from an earlier attachment
        // Let the PMIC find what a weak non-PD port can carry, once per
        // attachment and adapter type, after APSD has named the type.
        p.aicl = !aiclDone && (serialVote(f) || (f.usb.adapterType && (s.computerPort || (s.portKnown && !s.pd))));
    }

    // After the levers moved: a finished return to 5 V releases the votes.
    void settle(const Facts &f, const Source &s, const Levers &l, uint32_t fixedMv, uint64_t now) {
        if (!s.online) return;
        if (suspended && l.same(Icl, releaseUA)) { suspended = vote = false; aiclDone = false; }
        if (vote && !pump.evidence && l.same(Icl, releaseUA)) vote = false;
        if (serialVote(f)) vote = true;
        if (path == Fixed9) {
            if (!pdoTakenAt && l.same(Pdo, fixedMv)) pdoTakenAt = now;
            return;
        }
        if (pdoTouched && l.same(Pdo, defaultMv) && f.usb.vbusUV < risenUV) pdoTouched = false;
        if (iclTouched && !pdoTouched && l.same(Icl, iclSaved)) iclTouched = false;
    }
};
}

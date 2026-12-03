// SPDX-License-Identifier: BSD-2-Clause-Patent
// Charging as one model: the charger firmware executes, the AP decides.
// Each decision takes one snapshot, computes the lever values it wants from
// the snapshot and a small explicit state (input path, cell supervisor,
// saved firmware values), compares them with the values the firmware has
// acknowledged and writes the first one that differs. The cell supervision
// follows qcom_battmgr_buck_tick/buck_apply/buck_pause/buck_release and the
// raised-input battery limit qcom_battmgr_pd_fcc of qcom_battmgr.c at
// yzddmr6/linux-sm8750@923afcd8b90b. The charge pump path follows the
// serial (SUPERVOOC) line of qcom_battmgr_pd_update and the buck tail after
// it: the model opens and closes the pump session, suspends the buck input
// for it and runs the FFC stages when it ends normally.
#pragma once
#include "ChargeCell.h"
#include "ChargeEnvelope.h"
#include "ChargeSupply.h"

namespace erhaipower {
struct ChargeModel {
    uint32_t fixedMv = 9000, maxInputUA = 3000000, pumpSourceUA = 2000000; // board values
    Cell cell;
    Supply supply;
    Levers levers;
    CellSample sample = {};           // the last good one
    bool online = false, portConnected = false, held = false, stallOff = false;
    bool releasing = false, releaseEnable = false;
    bool fccTouched = false, pendingOffline = false;
    Plan planned;                     // the last decision's plan
    uint32_t fccSaved = 0;
    uint64_t correctAt[2] = {};       // CHG_EN, FCC readback corrections
    uint64_t holdSince = 0;           // a pump source's VBUS reset, 0 none
    bool detaching = false;           // the source went away: the attachment ends once the session closed
    bool attachmentEnded = false;     // the attachment counter moved during this offline period
    unsigned pumpCloseTimeouts = 0;   // withdrawn sessions taken as closed without a report (telemetry)
    unsigned pumpOpenTimeouts = 0;    // opened sessions that never answered, counted failed (telemetry)
    // The pump's connector gate is measured once it stepped with the source
    // online: until then (3 s at most) a closed gate is no reason for 9 V.
    uint32_t gateSeq = 0;             // PumpWant::sequence when online rose or the attachment changed
    uint64_t gateAt = 0;
    bool pumpFirst = false;           // this decision keeps 5 V for the pump
    PumpWant pumpWant;                // for the pump session, after each decision
    Write last;                       // the last finished write
    int lastResult = 0;

    static bool validLimit(unsigned n) { return n == 0 || n == 80; }
    bool full() const { return online && cell.phase == Cell::Full; }
    bool raised(const Facts &f) const { return online && supply.path == Supply::Fixed9 && Supply::risen(f); }
    // The input is changing: a 9 V request taken while VBUS is not there
    // yet, a pump session open or closing, a retry waiting for 5 V or a
    // source reset.
    bool rising(const Facts &f) const {
        const PumpRoute &r = supply.pump;
        return (online && supply.path == Supply::Fixed9 && levers.same(Pdo, fixedMv) && !Supply::risen(f)) ||
            holdSince != 0 || (online && (r.open || r.closing || r.reserved || pumpFirst));
    }
    // A kept pump tail outlives the source's power: the plug is detected,
    // nothing arrives. Past the reset window that source charges nothing.
    bool unpowered(uint64_t now) const { return holdSince && now >= holdSince + PumpRoute::resetMs; }
    // A computer port needs no wake lock; a pump source that came back from
    // its reset as one, or a pump tail, does.
    bool computerPort(const Facts &f) const {
        return classify(f, fixedMv).computerPort && !supply.pump.evidence && !cell.ffc();
    }

    // The channel was rebuilt: the firmware kept its state, the replies were lost.
    void transportReset() { levers.forget(); }
    // The charger service restarted: its input votes are gone too. What the
    // pump path learnt about this attachment stays.
    void firmwareReset() {
        const PumpRoute pump = supply.pump;
        levers.forget(); supply = {}; supply.pump = pump; fccTouched = false;
    }
    // After a system sleep the firmware may have changed anything.
    void wake() { levers.forget(); }

    void ack(int result, uint64_t now) {
        if (!levers.inFlight) return;
        const Write w = levers.pending;
        levers.inFlight = false;
        last = w; lastResult = result;
        if (!result) {
            levers.applied[w.lever] = {true, w.value};
            if (w.lever == Aicl) supply.aiclDone = true;
        } else {
            levers.applied[w.lever] = {};
            levers.retryAt[w.lever] = now + Levers::retryMs;
        }
        // Offline, the input votes are restored once and then forgotten; the
        // pump path's votes only once released (a suspension that outlived
        // the removal would stop the next charge).
        if (pendingOffline && w.lever == Icl) supply.iclTouched = false;
        if (pendingOffline && w.lever == Icl && !result) supply.suspended = supply.vote = false;
        if (pendingOffline && w.lever == Pdo) supply.pdoTouched = false;
    }

    Write decide(const Facts &f, uint64_t now) {
        // A buck sample belongs to the decision that read it.
        if (levers.inFlight) { pumpWant.buckSampled = false; pumpWant.buckUA = 0; return {}; }
        const Source s = classify(f, fixedMv);
        pumpResult(f, now);
        // A pump source resetting its output is no removal: only the pump
        // session closes, nothing is written.
        const bool hold = edges(f, s, now);
        if (detaching && f.usb.known && !supply.pump.open && !supply.pump.closing) {
            if (!keepTail(f, now)) endAttachment(now);
            else if (!holdSince) detaching = false;    // back, with its tail
        }
        if (hold) { publish(now); return {}; }
        if (f.battery.known)
            held = validLimit(f.limit) && f.limit &&
                (f.battery.capacity >= f.limit * 100 || (held && f.battery.capacity >= (f.limit - 5) * 100));
        // The pump path decides on the cell state before this sample, and
        // the cell supervisor stands aside while a pump session runs or
        // closes (pd_update, then buck_tick; serial_stop keeps serial_probe
        // until the session is stopped).
        PumpRoute &r = supply.pump;
        pumpFirst = false;
        if (online && f.usb.known) pumpRoute(f, s, now);
        const bool session = online && (r.open || r.closing);
        if (online && !session) supervise(f, now);

        Plan p;
        if (session) {}
        else if (online && !f.battery.known) pausePlan(p);
        else if (online && cell.normalFvMv) cellPlan(cell, held || stallOff, p);
        else if (releasing) releasePlan(p);
        fccPlan(f, p);
        // Without the USB fields the input side keeps what it has.
        if (f.usb.known) {
            const bool allowed = online && !f.stop && !cell.timeLimited && !cell.overVoltage &&
                cell.tempRegion != 0 && cell.tempRegion != 8;
            if (r.tail && levers.same(ChgEn, 0)) r.tailOff = true;
            // The buck input is suspended when the session asks, and stays so
            // until the session is closed and, after a normal end, the buck
            // output is off: only qcom_battmgr_serial_stop releases it.
            const bool buckOff = (online && r.open && f.pump.needsBuckOff) ||
                (supply.suspended && (r.open || r.closing || (r.tail && !r.tailOff)));
            supply.update(f, s, allowed, maxInputUA, now, r.reserved || pumpFirst);
            supply.settle(f, s, levers, fixedMv, now);
            // Suspended from the moment it is asked: a lost answer may have taken it.
            if (buckOff) supply.suspended = true;
            supply.plan(f, s, fixedMv, p, buckOff, pumpSourceUA);
            pumpReason(f, s);
        }
        if (releasing && levers.cellDone(p)) { cell = {}; releasing = false; }
        publish(now);
        // The pump session takes a buck sample once the firmware acknowledged
        // the suspension; this snapshot was read after that answer.
        pumpWant.buckSampled = pumpWant.session && f.pump.needsBuckOff && !f.pump.buckReady &&
            levers.same(Icl, Supply::suspendUA) && f.usb.known && f.usb.ibusKnown;
        pumpWant.buckUA = pumpWant.buckSampled ? f.usb.ibusUA : 0;

        const Write w = levers.next(p, now);
        if (w.valid) { levers.inFlight = true; levers.pending = w; pendingOffline = !online; }
        planned = p;
        return w;
    }

private:
    // What the pump session gets from this decision. Each change of the
    // session, online or the attachment is a new want; a report answers it
    // once the session stepped with it (PumpStatus::seen).
    void publish(uint64_t now) {
        const bool want = online && supply.pump.open;
        if (want != pumpWant.session || online != pumpWant.online) pumpWant.sequence++;
        if (want && !pumpWant.session) supply.pump.openSeq = pumpWant.sequence;
        if (online && !pumpWant.online) { gateSeq = pumpWant.sequence; gateAt = now; }
        pumpWant.session = want;
        pumpWant.online = online;
        pumpWant.buckSampled = false;
        pumpWant.buckUA = 0;
    }
    // The model ends an attachment for the pump session: it detaches.
    void nextAttachment(uint64_t now) {
        pumpWant.attachment++;
        pumpWant.sequence++;
        // A new attachment starts the connector gate again.
        if (online) { gateSeq = pumpWant.sequence; gateAt = now; }
    }

    // The session's own outcome, taken once, and the end of a withdrawal.
    // Only a report made with this session open counts, or one made after
    // its withdrawal by a session that had seen it open: any other may still
    // show the previous session's kept result.
    void pumpResult(const Facts &f, uint64_t now) {
        PumpRoute &r = supply.pump;
        if (!online || !(r.open || r.closing)) return;
        const PumpStatus &st = f.pump;
        if (st.seen == r.openSeq) r.acked = true;
        const bool mine = st.seen == r.openSeq || (r.acked && st.seen == pumpWant.sequence);
        if (mine && st.ready && st.faulted) r.blocked = true;
        if (mine && !r.resulted && st.end != PumpStatus::Running && (r.open || st.end != PumpStatus::Idle)) {
            r.resulted = true;
            // Idle on an open session: it is not running and never said why.
            // A failure that the source's own reset caused is no failure of
            // the pump path; one the session had before is kept through it.
            if (st.end == PumpStatus::Tail) startTail(now);
            else if (!st.sourceLost) r.fail(now);
        }
        if (r.open) {
            if (st.seen == r.openSeq && st.end != PumpStatus::Running) withdraw(now);
            // A session that never answered its open counts as failed; the
            // next path takes over at once.
            else if (!r.acked && now >= r.openedAt + PumpRoute::openMs) {
                pumpOpenTimeouts++;
                r.resulted = true;
                r.fail(now);
                r.open = false;
                closed();
            }
            return;
        }
        if (st.seen == pumpWant.sequence && st.end != PumpStatus::Running) closed();
        else if (now >= r.closingAt + PumpRoute::closeMs) { pumpCloseTimeouts++; closed(); }
    }
    // A normal pump end hands the cell to the buck tail (qcom_battmgr_tail_owned).
    void startTail(uint64_t now) {
        PumpRoute &r = supply.pump;
        r.tail = r.tailServed = true;
        r.tailOff = false;
        r.tailAt = now;
        if (cell.phase == Cell::Off) cell.start(now);
        cell.pumpDone(now);
    }
    // Withdrawn, the session keeps the pump path and the suspended buck
    // input until it reports closed (serial_stop: nothing is released
    // before the session stopped).
    void withdraw(uint64_t now) {
        PumpRoute &r = supply.pump;
        if (!r.open) return;
        r.open = false;
        r.closing = true;
        r.closingAt = now;
    }
    void closed() {
        PumpRoute &r = supply.pump;
        r.closing = false;
        r.reserved = false;
        if (supply.path == Supply::Pump) supply.leave();
        supply.aiclDone = false;
    }
    // qcom_battmgr_keep_serial_tail: a reset after a normal end is no
    // removal while the plug is detected or VBUS is above 2.5 V.
    bool keepTail(const Facts &f, uint64_t now) const {
        const PumpRoute &r = supply.pump;
        return r.tail && (now < r.tailAt + PumpRoute::resetMs || (f.usb.cidKnown && f.usb.cid) ||
                          f.usb.vbusUV >= PumpRoute::presentUV);
    }
    // Linux's offline pass, here once the session is closed: what was learnt
    // about this attachment goes, so evidence never reaches the next source.
    // Kept until removal: a protection lock, and failures with their backoff
    // (only failures from before the reset are counted; Linux clears both
    // here, so the reset a failed session causes would undo them).
    void endAttachment(uint64_t now) {
        const PumpRoute old = supply.pump;
        PumpRoute &r = supply.pump;
        r = {};
        r.blocked = old.blocked;
        r.backoff = old.backoff; r.failures = old.failures; r.retryAt = old.retryAt;
        r.detected = old.detected; r.detectedAt = old.detectedAt;
        // ... and its retry, also from 9 V where only a reason brings the pump back.
        r.once = old.backoff;
        nextAttachment(now);
        attachmentEnded = holdSince != 0;
        detaching = false;
    }

    // The cell side lets the pump start or keep running (can_probe).
    bool pumpCellOk(const Facts &f) const {
        return cell.phase != Cell::Full && !cell.disable && !cell.timeLimited && !held && !f.stop;
    }

    // The serial line of qcom_battmgr_pd_update: when to open the pump
    // session, when to withdraw it, when to try again. Runs online with the
    // USB fields known.
    void pumpRoute(const Facts &f, const Source &s, uint64_t now) {
        PumpRoute &r = supply.pump;
        const PumpStatus &st = f.pump;
        // A report from before the session saw the current want may still
        // describe the previous attachment.
        const bool fresh = st.seen == pumpWant.sequence;
        // Evidence of an SVOOC source for this attachment: its answer, a
        // delivery, or the firmware's own classification (real type 9).
        if (st.ready && ((fresh && (st.responded || st.delivering)) || (f.usb.realKnown && f.usb.realType == 9)))
            r.evidence = true;
        if (fresh && st.ready && st.faulted) r.blocked = true;
        // Another adapter type is another chance, unless it is a known pump
        // source that the firmware merely reclassified.
        if (f.usb.adapterType != r.detected) {
            if (!r.evidence) { r.failures = 0; r.backoff = false; }
            r.detected = f.usb.adapterType;
            r.detectedAt = now;
        }
        // A source that may be a charger gets one try per attachment, once
        // BC1.2 detection is over; no SVOOC answer, no second one.
        const bool guess = s.guess && !r.guessTried && now >= r.detectedAt + PumpRoute::guessMs;
        const bool dedicated = s.dedicated || r.evidence || guess;
        // Not measured is not hot: until a report saw the source online (3 s
        // at most) the connector gate says nothing.
        const bool reported = pumpWant.online && int32_t(st.seen - gateSeq) >= 0;
        const bool unmeasured = st.ready && !reported && (!pumpWant.online || now < gateAt + PumpRoute::openMs);
        const bool canProbe = dedicated && pumpCellOk(f) && !st.blocked;
        if (fresh && st.delivering) { r.deliveredNow(now); r.failures = 0; r.backoff = false; r.restore = false; }
        // A pump that was not ready (or a hot connector) at a charger earns one retry.
        if (dedicated && ((st.blocked && !unmeasured) || !st.ready)) r.missing = true;
        if (!st.blocked && st.ready && r.missing) { r.missing = false; r.once = true; }
        // From working fixed 9 V, retry the pump in its slots when there is
        // reason to (qcom_battmgr_retry_routes).
        const bool stable = (supply.path == Supply::Fixed9 && Supply::risen(f)) || (fresh && st.delivering);
        if (stable && !r.stableSeen) { r.stableSeen = true; r.stableSince = now; }
        if (!canProbe || r.tail) r.reserved = false;
        else if (stable && !r.reserved && !r.open && !r.closing && st.ready && !r.blocked &&
                 (r.once || r.evidence || r.delivered) && r.slot(now)) {
            r.once = false;
            r.reserved = true;
            r.reserveUntil = now + PumpRoute::reserveMs;
        }
        if (r.reserved && supply.path == Supply::Fixed9) supply.leave();
        // An open session that may no longer run is withdrawn; until it
        // reports closed it keeps the pump path (a charger service restart
        // may have reset it).
        if (r.open && (!st.ready || !canProbe || r.tail || r.blocked || (fresh && st.faulted))) withdraw(now);
        if (r.open || r.closing) {
            if (r.open) r.once = r.restore = false;
            supply.path = Supply::Pump;
            return;
        }
        // The pump starts only at 5 V with the fixed contract fully undone,
        // the last suspension released, and once the cell side holds what it
        // last planned (one Linux pass completes buck_apply and serial_stop;
        // here each lever takes a decision). It is opened on a report that
        // answers the current want: after a new attachment the connector gate
        // starts closed.
        const bool idle = !r.tail && canProbe && fresh && !unmeasured && f.battery.known && levers.cellDone(planned) &&
            supply.path == Supply::Base && !supply.suspended &&
            !supply.pdoTouched && !supply.iclTouched &&
            f.usb.vbusUV >= PumpRoute::idleMinUV && f.usb.vbusUV <= PumpRoute::idleMaxUV;
        // Within the same 3 s, a pump that may start once the cell side holds
        // its plan keeps the source at 5 V: 9 V would only delay it.
        const bool allowed = st.ready && !r.blocked && (r.reserved || !r.backoff || now >= r.retryAt);
        pumpFirst = unmeasured || (allowed && !r.tail && canProbe && now < gateAt + PumpRoute::openMs &&
            supply.path == Supply::Base && !idle);
        if (r.reserved && !idle && now < r.reserveUntil) return;
        if (idle && allowed) {
            r.once = r.restore = false;
            r.open = true;
            r.openedAt = now;
            r.acked = r.resulted = false;
            if (!s.dedicated && !r.evidence) r.guessTried = true;
            supply.path = Supply::Pump;
            return;
        }
        r.reserved = false;
    }

    // Why the pump is not in use, where it could be.
    void pumpReason(const Facts &f, const Source &s) {
        const PumpRoute &r = supply.pump;
        if (!online || !f.pump.ready || !(s.dedicated || r.evidence)) return;
        Supply::Reason &why = supply.reason;
        if (supply.path == Supply::Pump) why = Supply::InUse;
        else if (r.tail) why = Supply::PumpDone;
        else if (r.blocked) why = Supply::PumpFaulted;
        else if (f.pump.blocked) why = Supply::PumpBlocked;
        else if (!pumpCellOk(f)) why = Supply::CellGate;
        else if (r.backoff && !r.evidence) why = Supply::PumpDeclined;
        else if (r.backoff || r.reserved) why = Supply::PumpBackoff;
    }

    // The firmware turns charging back on by itself around an attachment:
    // every acknowledged value is unknown on either edge and on a new port
    // partner (qcom_battmgr.c:2305-2309, 2358). Returns true while a pump
    // source's reset holds the attachment; an open session is withdrawn
    // when it starts.
    bool edges(const Facts &f, const Source &s, uint64_t now) {
        if (f.port.known) {
            if (f.port.connected && !portConnected) levers.forget();
            portConnected = f.port.connected;
        }
        // CHG_EN and FCC are read every cycle. A charger the firmware turned
        // back on against a stop, or a battery limit it changed, is written
        // again. The other CHG_EN direction is left alone: a firmware that
        // stops by itself is either protecting the cell or stalled, and the
        // stall has its own cycle. At most one correction per cell period, so
        // a firmware that rounds or overrides cannot turn this into a loop.
        Levers::Applied &en = levers.applied[ChgEn], &fcc = levers.applied[Fcc];
        if (f.battery.enableKnown && en.known && !en.value && f.battery.enable && now >= correctAt[0]) {
            en = {}; correctAt[0] = now + Levers::retryMs;
        }
        if (f.battery.fccKnown && fcc.known && fcc.value != f.battery.fccUA && now >= correctAt[1]) {
            fcc = {}; correctAt[1] = now + Levers::retryMs;
        }
        if (!f.usb.known) return holdSince != 0;
        if (s.online == online) {
            // VBUS is back after a pump source's reset; the firmware saw a removal.
            if (holdSince) { holdSince = 0; levers.forget(); supply.aiclDone = false; attachmentEnded = false; }
            return false;
        }
        // A SUPERVOOC adapter cuts VBUS for about 1.15 s when its session
        // ends. That is no removal within 3 s, and while a pump tail runs
        // not later either as long as the plug detection or VBUS says the
        // adapter is there (SERIAL_RESET_MS, qcom_battmgr_keep_serial_tail).
        // The session is withdrawn at once; the attachment ends (for the
        // pump) once it is closed, unless the tail is kept.
        const PumpRoute &r = supply.pump;
        if (online && !holdSince && (r.evidence || r.open || r.closing)) {
            holdSince = now;
            levers.forget();
            detaching = true;
            withdraw(now);
        }
        if (online && holdSince && (now < holdSince + PumpRoute::resetMs || keepTail(f, now))) return true;
        holdSince = 0;
        levers.forget();
        stallOff = false;
        online = s.online;
        detaching = false;
        if (online) {
            attachmentEnded = false;
            if (releasing) { cell = {}; releasing = false; }
            return false;
        }
        // Removal (qcom_battmgr_pd_update): withdraw the cell decisions
        // (buck_release) and restore the input votes.
        if (!attachmentEnded) nextAttachment(now);
        attachmentEnded = true;
        supply.unplug();
        if (cell.phase == Cell::Off) return false;
        releasing = true;
        releaseEnable = cell.phase != Cell::Full && !cell.overVoltage &&
            cell.tempRegion > 0 && cell.tempRegion < 8 && !held;
        return false;
    }

    void supervise(const Facts &f, uint64_t now) {
        if (cell.phase == Cell::Off) cell.start(now);
        if (!f.battery.known) { cell.breakCounts(); return; }
        sample = {f.battery.mv, f.battery.ma, f.battery.temp, int(f.battery.capacity / 100),
                  f.battery.cycles, f.battery.qualified};
        if (now < cell.nextSample) return;
        stallOff = false;
        if (!held) {
            cell.update(sample, now);
            cell.chargeTime(now);
        } else {
            // qcom_battmgr_buck_tick under a user hold: regions and limits only.
            cell.temperature(sample.temp);
            cell.normalLimits(sample);
            if (cell.phase != Cell::Normal && cell.phase != Cell::FfcFast) cell.disable = true;
            cell.nextSample = now + cellGateMs;
            // The charge time stops while held and starts over on resume,
            // as for a recharge from full.
            cell.chargeSince = now;
            cell.timeLimited = false;
        }
        // A recharge ends the tail and gives the pump its next chance: at
        // once where it delivered before, else one retry.
        if (cell.recharged) {
            PumpRoute &r = supply.pump;
            r.tail = false;
            if (r.tailServed) { r.deliveredNow(now); r.restore = true; }
            else r.once = true;
            r.backoff = false;
            r.failures = 0;
        }
        cell.recharged = false;
        // The firmware's own charge timers can end a charge the AP wants:
        // the enable is off until the next sample, then on again.
        if (cell.stalled(sample, !cell.disable && !cell.timeLimited && !held, now)) stallOff = true;
    }

    // qcom_battmgr_buck_apply.
    void cellPlan(const Cell &c, bool off, Plan &p) const {
        bool enable = !c.disable && !c.timeLimited && !off;
        if (c.tempRegion >= 7 && sample.mv > c.fvMv - cellWarmFvMarginMv && !levers.same(Fv, uint32_t(c.fvMv)))
            enable = false;
        const Levers::Applied &fv = levers.applied[Fv];
        p.disableFirst = !enable || !levers.applied[ChgEn].known || !fv.known || fv.value < uint32_t(c.fvMv);
        // oplus_comm_check_allow_set_fv keeps the power path above a warm cell.
        if (c.tempRegion < 7 || sample.mv <= c.fvMv - cellWarmFvMarginMv) p.fv = {true, uint32_t(c.fvMv)};
        // HAL set_full_para_qbg: the newer enum has an extra region after 1;
        // the FFC stage field counts wait, fast and idle from 1.
        const int region = c.tempRegion >= 2 ? c.tempRegion + 1 : c.tempRegion;
        const int ffc = c.ffc() ? c.phase - Cell::FfcWait + 1 : 0;
        p.fullPara = {true, uint32_t(region << 3 | ffc << 1)};
        p.setFull = {true, c.phase == Cell::Full && c.tempRegion <= 6};
        p.enable = {true, enable};
    }

    // qcom_battmgr_buck_pause: no usable sample, so no charging, normal FV.
    void pausePlan(Plan &p) const {
        p.disableFirst = true;
        if (cell.normalFvMv && cell.tempRegion < 7) p.fv = {true, uint32_t(cell.normalFvMv)};
        p.enable = {true, 0};
    }

    // qcom_battmgr_buck_release: the normal float voltage, the firmware's
    // charge current and the enable the next attachment should start from.
    void releasePlan(Plan &p) const {
        if (!cell.normalFvMv) { p.enable = {true, !held}; return; }
        Cell c = cell;
        c.phase = Cell::Normal; c.disable = true; c.fvMv = c.normalFvMv; c.fccMa = 0;
        cellPlan(c, true, p);
        p.disableFirst = !levers.applied[ChgEn].known || !levers.same(Fv, uint32_t(c.normalFvMv));
        p.enable = {true, releaseEnable && levers.same(Fv, uint32_t(c.normalFvMv))};
    }

    // Battery-side limit: the cell supervisor's own vote, else on the raised
    // input the cell envelope (qcom_battmgr_pd_fcc, not during a pump tail),
    // else the firmware's own value, read and saved before the first write
    // and written back after.
    void fccPlan(const Facts &f, Plan &p) {
        uint32_t want = 0;
        if (online && f.battery.known && cell.normalFvMv && cell.fccMa) want = uint32_t(cell.fccMa) * 1000;
        else if (raised(f) && f.battery.known && !held && sample.qualified && f.battery.fccMaxKnown &&
                 (cell.phase == Cell::Off || cell.phase == Cell::Normal) && !supply.pump.tail) {
            if (const envelope::Step *step = envelope::entry(sample.soc, sample.temp < 0 ? -1 : sample.temp, sample.mv)) {
                const uint32_t curve = uint32_t(step->ma) * 2000;
                want = curve < f.battery.fccMaxUA ? curve : f.battery.fccMaxUA;
            }
        }
        if (want && !fccTouched) {
            if (!f.battery.fccKnown) return;
            fccSaved = f.battery.fccUA; fccTouched = true;
        }
        if (want) { p.fcc = {true, want}; return; }
        if (!fccTouched) return;
        if (levers.same(Fcc, fccSaved)) { fccTouched = false; return; }
        p.fcc = {true, fccSaved};
    }
};
}

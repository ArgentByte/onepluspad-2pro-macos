// SPDX-License-Identifier: BSD-2-Clause-Patent
// Charging as one model: the charger firmware executes, the AP decides.
// Each decision takes one snapshot, computes the lever values it wants from
// the snapshot and a small explicit state (input path, cell supervisor,
// saved firmware values), compares them with the values the firmware has
// acknowledged and writes the first one that differs. The cell supervision
// follows qcom_battmgr_buck_tick/buck_apply/buck_pause/buck_release and the
// raised-input battery limit qcom_battmgr_pd_fcc of qcom_battmgr.c at
// yzddmr6/linux-sm8750@923afcd8b90b.
#pragma once
#include "ChargeCell.h"
#include "ChargeEnvelope.h"
#include "ChargeSupply.h"

namespace erhaipower {
struct ChargeModel {
    uint32_t fixedMv = 9000, maxInputUA = 3000000; // board values
    Cell cell;
    Supply supply;
    Levers levers;
    CellSample sample = {};           // the last good one
    bool online = false, portConnected = false, held = false, stallOff = false;
    bool releasing = false, releaseEnable = false;
    bool fccTouched = false, pendingOffline = false;
    uint32_t fccSaved = 0;
    uint64_t correctAt[2] = {};       // CHG_EN, FCC readback corrections
    Write last;                       // the last finished write
    int lastResult = 0;

    static bool validLimit(unsigned n) { return n == 0 || n == 80; }
    bool full() const { return online && cell.phase == Cell::Full; }
    bool raised(const Facts &f) const { return online && supply.path == Supply::Fixed9 && Supply::risen(f); }
    // The 9 V request is taken and VBUS is not there yet.
    bool rising(const Facts &f) const {
        return online && supply.path == Supply::Fixed9 && levers.same(Pdo, fixedMv) && !Supply::risen(f);
    }

    // The channel was rebuilt: the firmware kept its state, the replies were lost.
    void transportReset() { levers.forget(); }
    // The charger service restarted: its input votes are gone too.
    void firmwareReset() { levers.forget(); supply = {}; fccTouched = false; }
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
        // Offline, the input votes are restored once and then forgotten.
        if (pendingOffline && w.lever == Icl) supply.iclTouched = false;
        if (pendingOffline && w.lever == Pdo) supply.pdoTouched = false;
    }

    Write decide(const Facts &f, uint64_t now) {
        if (levers.inFlight) return {};
        const Source s = classify(f, fixedMv);
        edges(f, s, now);
        if (f.battery.known)
            held = validLimit(f.limit) && f.limit &&
                (f.battery.capacity >= f.limit * 100 || (held && f.battery.capacity >= (f.limit - 5) * 100));
        if (online) supervise(f, now);

        Plan p;
        if (online && !f.battery.known) pausePlan(p);
        else if (online && cell.normalFvMv) cellPlan(cell, held || stallOff, p);
        else if (releasing) releasePlan(p);
        fccPlan(f, p);
        // Without the USB fields the input side keeps what it has.
        if (f.usb.known) {
            const bool allowed = online && !f.stop && !cell.timeLimited && !cell.overVoltage &&
                cell.tempRegion != 0 && cell.tempRegion != 8;
            supply.update(f, s, allowed, maxInputUA, now);
            supply.settle(f, s, levers, fixedMv, now);
            supply.plan(f, s, fixedMv, p);
        }
        if (releasing && levers.cellDone(p)) { cell = {}; releasing = false; }

        const Write w = levers.next(p, now);
        if (w.valid) { levers.inFlight = true; levers.pending = w; pendingOffline = !online; }
        return w;
    }

private:
    // The firmware turns charging back on by itself around an attachment:
    // every acknowledged value is unknown on either edge and on a new port
    // partner (qcom_battmgr.c:2305-2309, 2358).
    void edges(const Facts &f, const Source &s, uint64_t now) {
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
        if (!f.usb.known || s.online == online) return;
        levers.forget();
        stallOff = false;
        online = s.online;
        if (online) {
            if (releasing) { cell = {}; releasing = false; }
            return;
        }
        // Removal (qcom_battmgr_pd_update): withdraw the cell decisions
        // (buck_release) and restore the input votes.
        supply.unplug();
        if (cell.phase == Cell::Off) return;
        releasing = true;
        releaseEnable = cell.phase != Cell::Full && !cell.overVoltage &&
            cell.tempRegion > 0 && cell.tempRegion < 8 && !held;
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
            if (cell.phase != Cell::Normal) cell.disable = true;
            cell.nextSample = now + cellGateMs;
            // The charge time stops while held and starts over on resume,
            // as for a recharge from full.
            cell.chargeSince = now;
            cell.timeLimited = false;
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
        // the FFC stage field stays 0 without a pump.
        const int region = c.tempRegion >= 2 ? c.tempRegion + 1 : c.tempRegion;
        p.fullPara = {true, uint32_t(region << 3)};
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
    // input the cell envelope (qcom_battmgr_pd_fcc), else the firmware's own
    // value, read and saved before the first write and written back after.
    void fccPlan(const Facts &f, Plan &p) {
        uint32_t want = 0;
        if (online && f.battery.known && cell.normalFvMv && cell.fccMa) want = uint32_t(cell.fccMa) * 1000;
        else if (raised(f) && f.battery.known && !held && sample.qualified && f.battery.fccMaxKnown &&
                 cell.phase != Cell::Full) {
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

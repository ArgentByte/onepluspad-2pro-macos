// SPDX-License-Identifier: BSD-2-Clause-Patent
// The pump session and the charge model run together through ChargePump.h, against a millisecond model of the two
// pumps, the adapter, the charger firmware and the shell between them. The shell does what the drivers must: it
// passes the model's want to step(), wakes the pump when the want changes and refreshes the model soon after the
// status changes. Build:
// c++ -std=c++17 -fsanitize=address,undefined -I.. -I../pump -I../protocol seam.cpp
// Run one scenario by naming it; without an argument all run. Each prints what it expects and what happened.
#include "PumpSession.h"
#include "ChargeModel.h"
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
using namespace erhaipump;
namespace ep = erhaipower;
using ep::PumpStatus;
using ep::PumpWant;

static uint8_t svooc(uint8_t mesg) { return uint8_t(0x04 << 5 | mesg << 1); }
static unsigned logical(uint16_t word) {
    const unsigned field = unsigned(word & 3) << 8 | word >> 8;
    unsigned v = 0;
    for (unsigned k = 0; k < 10; k++) v |= ((field >> (9 - k)) & 1) << k;
    return v;
}
static unsigned data(uint16_t w) { return logical(w) >> 3; }
static bool bit(uint16_t w, unsigned n) { return (data(w) >> n) & 1; }
static unsigned msbFirst(uint16_t w) {
    unsigned v = 0;
    for (unsigned k = 0; k < 7; k++) v |= ((data(w) >> k) & 1) << (6 - k);
    return v;
}
static uint16_t challengeCode(unsigned id, unsigned tmp) {
    static const int idL[7] = {6, 4, -1, 0, -1, -1, 2}, idH[7] = {-1, -1, 6, -1, 0, 4, -1};
    static const int tmpL[7] = {3, -1, 5, -1, -1, 1, -1}, tmpH[7] = {-1, 5, -1, 1, 2, -1, 3};
    unsigned l = 0, h = 0;
    for (unsigned k = 0; k < 7; k++) {
        if (idL[k] >= 0) l |= ((id >> k) & 1) << idL[k];
        if (idH[k] >= 0) h |= ((id >> k) & 1) << idH[k];
        if (tmpL[k] >= 0) l |= ((tmp >> k) & 1) << tmpL[k];
        if (tmpH[k] >= 0) h |= ((tmp >> k) & 1) << tmpH[k];
    }
    return uint16_t(h << 9 | l << 1);
}
enum : uint8_t { GetBattVol = 1, IsVbusOk = 2, AskCurrent = 3, AskFastchg = 4, TellModel = 5, Ident = 0x0c, AskBatModel = 0x0d };

struct Chip {
    uint8_t r[256] = {};
    uint64_t lastAccess = 0;
    int ibusMa = 0;
    Chip() { r[0x36] = 0x67; }
    bool on() const { return r[0x07] & 0x80; }
};

struct World {
    uint64_t now = 1000;
    // pumps
    Chip chip[2];
    bool routed = false;
    unsigned routedToPump = 0;             // routeDpdm(true) calls
    int failChip = -2; uint8_t failReg = 0; uint64_t failUntil = 0;
    int temps[2] = {30000, 30000};
    // source
    int vbusMv = 5000;
    bool plugged = true;
    bool pd = false;
    int adapterType = 2;                   // DCP; PD sources report 17
    uint64_t cutUntil = 0;
    // cell
    int cellMv = 3900, soc = 50, tempDdc = 250, cpExtraMv = 0, buckMa = 2000;
    // charger firmware
    uint32_t icl = 1500000; bool chgEn = true; uint32_t fcc = 4000000;
    bool fwInFlight = false; uint64_t ackAt = 0; ep::Write pending;
    // the two halves and the shell
    Session *s = nullptr;
    ep::ChargeModel m;
    PumpStatus st;
    PumpWant lastWant;
    uint64_t nextPump = 1000, nextModel = 1000;
    unsigned modelPeriodRising = 1000;
    uint64_t readyAfter = 0;
    unsigned limit = 0;
    // adapter
    enum AState { AIdle, AHand, AAsk, AVbus, ACur, ARun } as = AIdle;
    size_t si = 0;
    unsigned armSeen = 0, armGen = 0;
    uint64_t nextFrame = 0;
    unsigned id = 0, tmp = 0; uint16_t code = 0;
    unsigned curCode = 0;
    uint64_t lastCurAsk = 0;
    bool needCur = false;
    bool adapterSvooc = true;
    bool cutAtTail = false;                // the adapter cuts VBUS the moment the pump reports its tail
    // observations
    uint64_t overlapMs = 0;
    unsigned pdoWhilePump = 0, tailsTaken = 0, opens = 0, icl2aAfter = 0;
    uint64_t curveAt = 0, readyAt = 0, deliverAt = 0;
    std::vector<std::string> events;
    bool logModel = false;

    void ev(const char *fmt, ...) __attribute__((format(printf, 2, 3))) {
        char b[256]; va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
        char t[300]; snprintf(t, sizeof t, "%7llu %s", (unsigned long long)now, b);
        events.push_back(t);
    }
    bool online() const { return plugged && vbusMv > 0 && now >= cutUntil; }
    bool pumpOn() const { return chip[0].on() || chip[1].on(); }
    int pumpBusMa(int c) const { return chip[c].on() ? chip[c].ibusMa : 0; }
    bool buckActive() const { return online() && icl != 0 && chgEn; }
    int batteryMa() const { return 2 * (pumpBusMa(0) + pumpBusMa(1)) + (buckActive() ? buckMa : 0); }
    uint8_t read(unsigned c, uint8_t reg) {
        Chip &x = chip[c];
        x.lastAccess = now;
        auto code = [&](uint8_t rg) -> unsigned {
            switch (rg) {
            case 0x13: return unsigned(pumpBusMa(c) * 1000 / 1875);
            case 0x15: return unsigned((online() ? vbusMv : 0) * 100 / 375);
            case 0x19: case 0x1b: return unsigned((cellMv + cpExtraMv + (x.on() ? 150 : 0)) * 100 / 125);
            }
            return 0;
        };
        if (reg == 0x13 || reg == 0x15 || reg == 0x19 || reg == 0x1b) return uint8_t(code(reg) >> 8);
        if (reg == 0x14 || reg == 0x16 || reg == 0x1a || reg == 0x1c) return uint8_t(code(uint8_t(reg - 1)) & 0xff);
        if (reg == 0x06) return x.on() ? 0x04 : 0;
        const uint8_t v = x.r[reg];
        if (reg == 0x0f) x.r[reg] = 0;
        return v;
    }
    int write(unsigned c, uint8_t reg, uint8_t v) {
        Chip &x = chip[c];
        x.lastAccess = now;   // a NACKed transfer may still have reached the chip
        if (int(c) == failChip && reg == failReg && now < failUntil) return -5;
        if (reg == 0x07 && (v & 0x40)) { Chip f; memcpy(x.r, f.r, sizeof x.r); return 0; }
        if (c == 0 && reg == 0x2b && v == 0x81) armGen++;
        x.r[reg] = v;
        return 0;
    }
    static World *of(void *c) { return static_cast<World *>(c); }
    Hardware hw() {
        return {this,
            [](void *c, unsigned chip, uint8_t reg, uint8_t *v) { *v = of(c)->read(chip, reg); return 0; },
            [](void *c, unsigned chip, uint8_t reg, uint8_t v) { return of(c)->write(chip, reg, v); },
            [](void *c, unsigned chip, uint8_t reg, uint16_t *v) {
                World *w = of(c);
                *v = uint16_t(w->read(chip, reg) | w->read(chip, uint8_t(reg + 1)) << 8);
                return 0;
            },
            [](void *c, unsigned chip, uint8_t reg, uint16_t v) {
                World *w = of(c);
                const int a = w->write(chip, reg, uint8_t(v));
                const int b = w->write(chip, uint8_t(reg + 1), uint8_t(v >> 8));
                return a ? a : b;
            },
            [](void *c, bool pump) {
                World *w = of(c);
                w->routed = pump; w->routedToPump += pump;
                w->ev("route %s", pump ? "pump" : "soc");
                return 0;
            },
            [](void *c, unsigned which, int *mc) { *mc = of(c)->temps[which]; return 0; },
            [](void *c) { return of(c)->now; },
            [](void *) { return uint16_t(0x2a55); }};
    }
    World() {
        m.fixedMv = 9000; m.maxInputUA = 3000000; m.pumpSourceUA = 2000000;
        s = new Session(hw(), {4850000, 4500000});
        assert(s->probe(true, true));
    }
    ~World() { delete s; }

    ep::Facts facts() {
        ep::Facts f;
        f.battery.known = true; f.battery.mv = cellMv; f.battery.ma = batteryMa(); f.battery.temp = tempDdc;
        f.battery.capacity = unsigned(soc * 100); f.battery.cycles = 10; f.battery.qualified = true;
        f.battery.fccKnown = f.battery.fccMaxKnown = f.battery.enableKnown = true;
        f.battery.fccUA = fcc; f.battery.fccMaxUA = 6000000; f.battery.enable = chgEn;
        f.usb.known = true; f.usb.online = online(); f.usb.vbusUV = online() ? uint32_t(vbusMv) * 1000 : 0;
        f.usb.adapterType = online() ? uint32_t(adapterType) : 0; f.usb.iclUA = icl;
        f.usb.ibusKnown = true; f.usb.ibusUA = buckActive() ? 1200000 : 1000;
        f.usb.cidKnown = true; f.usb.cid = plugged;
        f.port.known = true; f.port.connected = plugged; f.port.sink = plugged;
        if (pd && online()) {
            f.port.pd = true; f.port.pdos = 2;
            f.port.pdo[0] = (5000 / 50) << 10 | 300; f.port.pdo[1] = (9000 / 50) << 10 | 200;
        }
        f.pump = st;
        f.limit = limit;
        if (now < readyAfter) f.pump.ready = false;
        return f;
    }
    // The charger firmware answers a write in 30 ms; a refresh cycle follows it.
    void modelCycle() {
        if (fwInFlight) {
            if (now < ackAt) { nextModel = ackAt; return; }
            fwInFlight = false;
            const ep::Write w = pending;
            if (w.lever == ep::Icl) { icl = w.value; ev("fw ICL=%u", w.value); }
            if (w.lever == ep::ChgEn) { chgEn = w.value; ev("fw CHG_EN=%u", w.value); }
            if (w.lever == ep::Fcc) fcc = w.value;
            if (w.lever == ep::Pdo) {
                if (pumpOn()) { pdoWhilePump++; ev("PDO %u requested while a pump switches", w.value); }
                ev("fw PDO=%u", w.value);
                if (pd && w.value == 9000 && online()) vbusMv = 9000;
                if (w.value == 5000 && online()) vbusMv = 5000;
            }
            m.ack(0, now);
            nextModel = now + 150;
            return;
        }
        const ep::Facts f = facts();
        const bool tail = m.supply.pump.tail;
        const ep::Write w = m.decide(f, now);
        const PumpWant &want = m.pumpWant;
        if (m.supply.pump.tail && !tail) { tailsTaken++; ev("model takes the tail"); }
        if (want.session != lastWant.session) { opens += want.session; ev("model want.session=%d (path %d)", want.session, m.supply.path); }
        if (want.attachment != lastWant.attachment) ev("model attachment %u", want.attachment);
        if (want.online != lastWant.online) ev("model online=%d", want.online);
        // The shell wakes the pump when the want changes.
        if (want.session != lastWant.session || want.attachment != lastWant.attachment ||
            want.online != lastWant.online || want.buckSampled) nextPump = now;
        lastWant = want;
        if (w.valid) {
            if (logModel) ev("model write lever %d = %u", w.lever, w.value);
            if (w.lever == ep::Icl && w.value == 2000000) icl2aAfter++;
            fwInFlight = true; pending = w; ackAt = now + 30;
            nextModel = ackAt;
        } else {
            nextModel = now + (m.rising(f) ? modelPeriodRising : 4000);
        }
    }
    void pumpStep() {
        Input in;
        in.want = m.pumpWant;
        in.gauge = {true, soc, tempDdc, cellMv, batteryMa(), 0};
        const PumpStatus old = st;
        const Output out = s->step(in);
        st = out.status;
        if (st.end != old.end) {
            ev("pump end %d -> %d (%s)", old.end, st.end, s->lastExit ? s->lastExit : "-");
            if (st.end == PumpStatus::Tail && cutAtTail) cutVbus();
        }
        if (st.needsBuckOff != old.needsBuckOff) { ev("pump needsBuckOff=%d", st.needsBuckOff); if (st.needsBuckOff) curveAt = now; }
        if (st.buckReady != old.buckReady) { ev("pump buckReady=%d", st.buckReady); if (st.buckReady) readyAt = now; }
        if (st.delivering != old.delivering) { ev("pump delivering=%d", st.delivering); if (st.delivering) deliverAt = now; }
        nextPump = now + (out.nextMs == Session::kIdle ? 250 : out.nextMs == 0 ? 1 : out.nextMs < 50 ? out.nextMs : 50);
        // A changed status or a recheck refreshes the model after one battery manager round trip.
        const bool changed = st.end != old.end || st.needsBuckOff != old.needsBuckOff || st.buckReady != old.buckReady ||
            st.delivering != old.delivering || st.faulted != old.faulted || st.responded != old.responded;
        if ((out.recheck || changed) && nextModel > now + 150) nextModel = now + 150;
    }
    void cutVbus() {
        ev("adapter: link lost, VBUS cut 1150 ms");
        cutUntil = now + 1150; vbusMv = 5000;
        chip[0].ibusMa = chip[1].ibusMa = 0;
    }
    uint16_t frame(uint8_t rx) {
        chip[0].r[0x2e] = rx; chip[0].r[0x2f] = 0x02;
        if (s->irq(now)) pumpStep();
        return uint16_t(chip[0].r[0x2c] | chip[0].r[0x2d] << 8);
    }
    void adapter() {
        if (now < nextFrame) return;
        const bool armed = routed && chip[0].r[0x2b] == 0x81 && online();
        if (!adapterSvooc) { nextFrame = now + 50; return; }
        if (!armed) {
            if (as == ARun || as == ACur || as == AVbus) cutVbus();
            as = AIdle; nextFrame = now + 20; return;
        }
        if (armGen != armSeen) {
            armSeen = armGen; as = AHand; si = 0; nextFrame = now + 100;
            vbusMv = 5000;
            chip[0].ibusMa = chip[1].ibusMa = 0;
            return;
        }
        switch (as) {
        case AIdle: nextFrame = now + 20; return;
        case AHand:
            switch (si) {
            case 0: frame(0xa8); break;
            case 1: id = data(frame(svooc(Ident))); break;
            case 2: tmp = data(frame(svooc(0))); code = challengeCode(id, tmp); break;
            case 3: case 4: case 5: case 6: frame(svooc(uint8_t((code >> (12 - 4 * (si - 3))) & 0xf))); break;
            case 7: frame(svooc(TellModel)); break;
            case 8: frame(svooc(0x6)); break;
            case 9: frame(svooc(0xc)); break;
            case 10: frame(svooc(AskBatModel)); break;
            default:
                frame(svooc(0));
                if (si == 16) as = AAsk;
            }
            si++; nextFrame = now + 20; return;
        case AAsk:
            if (bit(frame(svooc(AskFastchg)), 0)) { as = AVbus; ev("adapter: allowed"); }
            else frame(svooc(GetBattVol));
            nextFrame = now + 50; return;
        case AVbus: {
            const uint16_t r = frame(svooc(IsVbusOk));
            if (bit(r, 1) && bit(r, 2)) { as = ACur; ev("adapter: vbus normal"); }
            else if (bit(r, 2)) vbusMv = 2 * cellMv + 150;
            else vbusMv -= 50;
            nextFrame = now + 50; return;
        }
        case ACur:
        case ARun: {
            if (as == ACur || needCur || now >= lastCurAsk + 1000) {
                curCode = msbFirst(frame(svooc(AskCurrent)));
                lastCurAsk = now; needCur = false;
                if (as == ACur) ev("adapter: current code %u", curCode);
                as = ARun;
            } else {
                const uint16_t r = frame(svooc(GetBattVol));
                if ((data(r) & 0x7f) == 0x7f) needCur = true;
            }
            const int total = int(curCode) * 100;
            const bool s1 = chip[1].on();
            chip[0].ibusMa = s1 ? total / 2 : total;
            chip[1].ibusMa = s1 ? total / 2 : 0;
            nextFrame = now + 50; return;
        }
        }
    }
    void watchdog() {
        for (int c = 0; c < 2; c++) {
            Chip &x = chip[c];
            if (x.on() && (x.r[0x09] & 7) && now >= x.lastAccess + 1000) {
                x.r[0x07] &= ~0x80; ev("chip%d watchdog expired: CHG_EN off", c);
            }
        }
    }
    void tick() {
        watchdog();
        if (cutUntil && now >= cutUntil) { cutUntil = 0; ev("VBUS back at 5 V"); }
        adapter();
        if (now >= nextPump) pumpStep();
        if (now >= nextModel) modelCycle();
        if (pumpOn() && buckActive()) {
            if (!overlapMs) ev("OVERLAP: a pump switches while the buck draws (ICL %u)", icl);
            overlapMs++;
        }
    }
    void run(uint64_t ms) { for (uint64_t e = now + ms; now < e; now++) tick(); }
    template <class F> bool until(F f, uint64_t ms) {
        for (uint64_t e = now + ms; now < e; now++) { tick(); if (f()) return true; }
        return false;
    }
    bool delivering() { return until([&] { return chip[0].on() && as == ARun; }, 20000); }
    void dump(size_t from = 0) { for (size_t i = from; i < events.size(); i++) puts(events[i].c_str()); }
};

static bool verbose = false;
static unsigned failed = 0;
// One line per scenario: what it expects, what happened.
static void report(const char *name, bool ok, const char *expect, const char *fmt, ...) __attribute__((format(printf, 4, 5)));
static void report(const char *name, bool ok, const char *expect, const char *fmt, ...) {
    char b[512]; va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    printf("%-9s %s | expect: %s | got: %s\n", name, ok ? "PASS" : "FAIL", expect, b);
    failed += !ok;
}

int main(int argc, char **argv) {
    const char *only = nullptr;
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "-v")) verbose = true;
        else only = argv[i];
    }
    auto want = [&](const char *n) { return !only || !strcmp(only, n); };

    if (want("normal")) {   // SVOOC brick: delivery, then the pump's own full (cp-voltage-full) and the buck tail.
        World w;
        const bool ok = w.delivering();
        const uint64_t ready = w.readyAt - w.curveAt;
        w.run(5000);
        const uint32_t attachment = w.m.pumpWant.attachment;
        const size_t mark = w.events.size();
        w.cellMv = 4420;   // cp Vbat 4570 > 4550
        w.until([&] { return w.m.supply.pump.tail; }, 10000);
        w.run(20000);
        if (verbose) w.dump(mark);
        report("normal", ok && ready < 4000 && !w.overlapMs && w.tailsTaken == 1 && w.m.cell.ffc() &&
               w.m.pumpWant.attachment == attachment && !w.m.pumpWant.session && w.opens == 1,
               "delivers, curve->buck ready < 4 s, no overlap, one tail, FFC stage, attachment kept, no reopen",
               "delivered %d, curve->ready %llu ms, overlap %llu ms, tails %u, cell phase %d, attachment +%u, session %d, opens %u",
               ok, (unsigned long long)ready, (unsigned long long)w.overlapMs, w.tailsTaken, w.m.cell.phase,
               w.m.pumpWant.attachment - attachment, w.m.pumpWant.session, w.opens);
    }
    // A protection exit whose CHG_EN-off write is NACKed: the pump is fenced for its 1 s watchdog.
    for (int variant = 0; variant < 3; variant++) {
        const char *name = variant == 2 ? "nackpd" : variant ? "nack2" : "nack";
        if (!want(name)) continue;
        World w; w.logModel = true;
        if (variant == 1) w.readyAfter = 9000;   // the cell plan is applied before the session opens
        if (variant == 2) { w.pd = true; w.adapterType = 17; }
        const bool delivered = w.delivering();
        w.run(3000);
        const size_t mark = w.events.size();
        w.failChip = 0; w.failReg = 0x07; w.failUntil = w.now + 5000;
        w.cpExtraMv = 800;                   // cp Vbat >= 4800 twice: adc-limit
        w.until([&] { return !w.m.pumpWant.session; }, 3000);
        w.cpExtraMv = 0;
        const uint64_t failedAt = w.now;
        const unsigned opens = w.opens;
        uint64_t iclBack = 0, pumpOff = 0;
        w.until([&] {
            if (!pumpOff && !w.pumpOn()) pumpOff = w.now;
            if (!iclBack && w.icl) iclBack = w.now;
            return pumpOff && iclBack;
        }, 6000);
        w.run(6000);
        const bool nineOk = variant != 2 || w.vbusMv == 9000;
        // The failure came before the adapter's reset: it keeps its 30 s backoff through it. From 9 V the retry is
        // the first slot, 30 s after 9 V is stable again.
        w.until([&] { return w.opens > opens; }, 50000);
        const uint64_t reopen = w.opens > opens ? w.now - failedAt : 0;
        if (verbose) w.dump(mark);
        report(name, delivered && !w.overlapMs && !w.pdoWhilePump && pumpOff && iclBack >= pumpOff && !w.m.pumpCloseTimeouts &&
               nineOk && reopen >= 29000 && reopen <= (variant == 2 ? 45000u : 32000u),
               variant == 2 ? "PD brick: no overlap, ICL and 9 V only after the pump stopped, closed by report, 9 V, retry 30-45 s"
                            : "no overlap, ICL released only after the pump stopped, closed by report, retry 30-32 s",
               "delivered %d, overlap %llu ms, PDO while switching %u, pump off at %llu, ICL back at %llu, close timeouts %u, "
               "VBUS %d mV, reopened %llu ms after the failure", delivered, (unsigned long long)w.overlapMs, w.pdoWhilePump,
               (unsigned long long)pumpOff, (unsigned long long)iclBack, w.m.pumpCloseTimeouts, w.vbusMv,
               (unsigned long long)reopen);
    }
    // An original adapter with PD at insertion: the pump measures its connector first; cool, the pump without 9 V
    // first; hot, 9 V at once.
    for (int hot = 0; hot < 2; hot++) {
        const char *name = hot ? "pdhot" : "pdbrick";
        if (!want(name)) continue;
        World w; w.pd = true; w.adapterType = 17;
        if (hot) w.temps[1] = 85000;
        unsigned pdoBefore = 0;
        const bool delivered = w.until([&] {
            if (!w.m.pumpWant.session && w.vbusMv == 9000) pdoBefore++;
            return w.chip[0].on() && w.as == World::ARun;
        }, hot ? 10000 : 20000);
        const uint64_t at = w.now - 1000;
        if (verbose) w.dump();
        if (!hot)
            report(name, delivered && !pdoBefore && w.opens == 1 && at < 5000,
                   "the first session at 5 V, no 9 V before it, delivering within 5 s",
                   "delivering %d at %llu ms, ms at 9 V before %u, opens %u", delivered, (unsigned long long)at, pdoBefore, w.opens);
        else
            report(name, !delivered && !w.opens && w.vbusMv == 9000 && w.m.supply.pump.missing,
                   "no session, 9 V at once, a pump retry owed",
                   "delivering %d, opens %u, VBUS %d mV, retry owed %d", delivered, w.opens, w.vbusMv, w.m.supply.pump.missing);
    }
    if (want("held")) {   // The model closes the session itself: the user's 80 % limit.
        World w;
        w.delivering();
        w.run(3000);
        const size_t mark = w.events.size();
        w.logModel = true;
        w.limit = 80; w.soc = 80;
        uint64_t pumpOff = 0, iclBack = 0;
        w.until([&] {
            if (!pumpOff && !w.pumpOn()) pumpOff = w.now;
            if (!iclBack && w.icl) iclBack = w.now;
            return pumpOff && iclBack;
        }, 6000);
        w.run(6000);
        if (verbose) w.dump(mark);
        report("held", !w.overlapMs && pumpOff && iclBack >= pumpOff && !w.chgEn && !w.m.pumpWant.session,
               "no overlap, ICL released after the pump stopped, buck output off, no session",
               "overlap %llu ms, pump off at %llu, ICL back at %llu, CHG_EN %d, session %d", (unsigned long long)w.overlapMs,
               (unsigned long long)pumpOff, (unsigned long long)iclBack, w.chgEn, w.m.pumpWant.session);
    }
    if (want("reset")) {   // The adapter drops its link mid-CC (VBUS cut 1.15 s): no backoff, the pump starts again.
        World w;
        w.delivering();
        w.run(2000);
        const uint32_t attachment = w.m.pumpWant.attachment;
        const size_t mark = w.events.size();
        const uint64_t cut = w.now;
        w.cutVbus(); w.as = World::AIdle; w.armSeen = w.armGen;
        w.until([&] { return w.now > cut + 1150 && w.chip[0].on() && w.as == World::ARun; }, 40000);
        const uint64_t back = w.now - cut;
        if (verbose) w.dump(mark);
        report("reset", back < 10000 && !w.m.supply.pump.backoff && w.m.supply.pump.failures == 0 &&
               w.m.pumpWant.attachment == attachment + 1 && w.m.online && !w.overlapMs,
               "delivering again within 10 s of the cut, no backoff, one attachment end, model online throughout",
               "delivering again %llu ms after the cut, backoff %d, failures %u, attachment +%u, online %d, overlap %llu ms",
               (unsigned long long)back, w.m.supply.pump.backoff, w.m.supply.pump.failures,
               w.m.pumpWant.attachment - attachment, w.m.online, (unsigned long long)w.overlapMs);
    }
    if (want("slowfw")) {   // The model's refresh while rising at 1, 2 and 3 s against the pump's 4 s allow deadline.
        char got[256] = ""; size_t n = 0; bool ok = true;
        for (unsigned period : {1000u, 2000u, 3000u}) {
            World w; w.modelPeriodRising = period;
            const bool d = w.until([&] { return w.chip[0].on() && w.as == World::ARun; }, 40000);
            const uint64_t ready = w.readyAt - w.curveAt;
            ok = ok && d && ready < 4000 && !w.s->rehandshakes;
            n += snprintf(got + n, sizeof got - n, "%s%u ms: curve->ready %llu ms, rehandshakes %u", n ? "; " : "",
                          period, (unsigned long long)ready, w.s->rehandshakes);
        }
        report("slowfw", ok, "delivers at every refresh period, curve->ready < 4 s, no re-handshake", "%s", got);
    }
    if (want("unplug")) {   // Unplugged while delivering, a computer port plugged in within 2 s.
        World w;
        w.delivering();
        w.run(1000);
        const size_t mark = w.events.size();
        w.plugged = false; w.vbusMv = 0; w.chip[0].ibusMa = w.chip[1].ibusMa = 0; w.as = World::AIdle;
        w.run(2000);
        const unsigned routes = w.routedToPump, votes = w.icl2aAfter;
        w.plugged = true; w.vbusMv = 5000; w.adapterSvooc = false; w.adapterType = 1;
        w.run(30000);
        if (verbose) w.dump(mark);
        report("unplug", w.routedToPump == routes && !w.routed && !w.st.responded && !w.m.supply.pump.evidence &&
               w.icl2aAfter == votes && !w.m.pumpWant.session,
               "D+/D- never taken from the computer port, no evidence or answer carried over, no 2 A vote",
               "D+/D- to the pump %u times after the replug, routed %d, responded %d, evidence %d, 2 A votes %u, session %d",
               w.routedToPump - routes, w.routed, w.st.responded, w.m.supply.pump.evidence, w.icl2aAfter - votes,
               w.m.pumpWant.session);
    }
    if (want("rawdetach")) {   // The shell detaches only on want.attachment: the tail survives the adapter's reset.
        World w;
        w.delivering();
        w.run(3000);
        const uint32_t attachment = w.m.pumpWant.attachment;
        const size_t mark = w.events.size();
        w.cellMv = 4420;
        w.run(60000);
        if (verbose) w.dump(mark);
        report("rawdetach", w.m.pumpWant.attachment == attachment && w.tailsTaken == 1 && w.m.supply.pump.tail &&
               w.opens == 1 && !w.pumpOn() && !w.routed,
               "attachment kept through the reset, the tail taken once and kept, no new session, pumps off, D+/D- at the SoC",
               "attachment +%u, tails %u, tail %d, cell phase %d, opens %u, pump on %d, routed %d",
               w.m.pumpWant.attachment - attachment, w.tailsTaken, w.m.supply.pump.tail, w.m.cell.phase, w.opens,
               w.pumpOn(), w.routed);
    }
    if (want("tailcut")) {   // The adapter cuts VBUS the moment the pump reports its tail, before the model sees it.
        World w; w.cutAtTail = true;
        w.delivering();
        w.run(3000);
        const uint32_t attachment = w.m.pumpWant.attachment;
        const size_t mark = w.events.size();
        w.cellMv = 4420;
        w.run(30000);
        if (verbose) w.dump(mark);
        report("tailcut", w.tailsTaken == 1 && w.m.supply.pump.tail && w.m.cell.ffc() &&
               w.m.pumpWant.attachment == attachment && w.opens == 1 && !w.overlapMs,
               "the tail taken from the closing session, FFC stage, attachment kept, no new session, no overlap",
               "tails %u, tail %d, cell phase %d, attachment +%u, opens %u, overlap %llu ms", w.tailsTaken,
               w.m.supply.pump.tail, w.m.cell.phase, w.m.pumpWant.attachment - attachment, w.opens,
               (unsigned long long)w.overlapMs);
    }
    if (want("recharge")) {   // Full after the tail, then a recharge: the session opens again; the old result stays old.
        World w;
        w.delivering();
        w.run(3000);
        w.cellMv = 4490; w.soc = 100; w.buckMa = 100;
        w.until([&] { return w.m.full(); }, 120000);
        const bool full = w.m.full();
        const size_t mark = w.events.size();
        w.cellMv = 4380;
        const bool reopened = w.until([&] { return w.m.pumpWant.session; }, 60000);
        w.run(3000);
        if (verbose) w.dump(mark);
        report("recharge", full && reopened && w.opens == 2 && w.tailsTaken == 1 && !w.m.cell.ffc() && w.st.end != PumpStatus::Tail,
               "full after the tail, the session opens again on recharge, the kept tail result not taken twice",
               "full %d, reopened %d, opens %u, tails %u, cell phase %d, pump end %d", full, reopened, w.opens,
               w.tailsTaken, w.m.cell.phase, w.st.end);
    }
    if (failed) { printf("FAIL: %u scenario(s)\n", failed); return 1; }
    puts("PASS: pump session and charge model through the seam");
    return 0;
}

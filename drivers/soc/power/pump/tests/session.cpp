// SPDX-License-Identifier: BSD-2-Clause-Patent
// The SUPERVOOC session against a register model of the two SC8547A and a scripted adapter. Build:
// c++ -std=c++17 -fsanitize=address,undefined -I.. -I../.. session.cpp
// Expected values come from drivers/power/supply/sc8547a.c at yzddmr6/linux-sm8750@923afcd8b90b; "L1234" is a
// line there. The adapter encodes its frames and decodes the replies from the protocol definition, not from the
// session's code.
#include "PumpSession.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <functional>
#include <vector>
using namespace erhaipump;
using erhaipower::PumpStatus;

namespace {
struct Access { uint64_t t; int chip; bool write; uint8_t reg; uint16_t value; };
constexpr int kRoute = -1;   // a D+/D- switch in the log, value 1 for the pump

struct Pump {
    uint8_t r[256] = {};
    int vbusMv = 5000, vbatMv = 3900, ibusMa = 0;
    Pump() { r[0x36] = 0x67; }
    bool on() const { return r[0x07] & 0x80; }
    // ADC results, high byte first (L195-201: 3.75 mV, 1.875 mA, 1.25 mV a step).
    unsigned code(uint8_t reg) const {
        switch (reg) {
        case 0x13: return unsigned((on() ? ibusMa : 0) * 1000 / 1875);
        case 0x15: return unsigned(vbusMv * 100 / 375);
        case 0x19: case 0x1b: return unsigned(vbatMv * 100 / 125);
        }
        return 0;
    }
    uint8_t read(uint8_t reg) {
        if (reg == 0x13 || reg == 0x15 || reg == 0x19 || reg == 0x1b) return uint8_t(code(reg) >> 8);
        if (reg == 0x14 || reg == 0x16 || reg == 0x1a || reg == 0x1c) return uint8_t(code(uint8_t(reg - 1)) & 0xff);
        if (reg == 0x06) return on() ? 0x04 : 0;   // switching
        const uint8_t v = r[reg];
        if (reg == 0x0f) r[reg] = 0;               // read to clear
        return v;
    }
    void write(uint8_t reg, uint8_t v) {
        if (reg == 0x07 && (v & 0x40)) {           // REG_RESET
            Pump fresh;
            memcpy(r, fresh.r, sizeof r);
            return;
        }
        r[reg] = v;
    }
};

// The adapter side of the frame protocol. A frame is head (bits 7:5) and a 4-bit message (bits 4:1); the 0xA8 sync
// frame carries a VOOC2 head (L258, L1612-1624). A reply word is the 10-bit field written to TX (REG_2C low, REG_2D
// high) whose bit 9 - k is logical bit k: bits 2:0 the head, bits 9:3 seven data bits (L1570-1587, L2101-2106).
uint8_t svooc(uint8_t mesg) { return uint8_t(0x04 << 5 | mesg << 1); }
unsigned logical(uint16_t word) {
    const unsigned field = unsigned(word & 3) << 8 | word >> 8;
    unsigned v = 0;
    for (unsigned k = 0; k < 10; k++) v |= ((field >> (9 - k)) & 1) << k;
    return v;
}
unsigned head(uint16_t word) { return logical(word) & 7; }
unsigned data(uint16_t word) { return logical(word) >> 3; }
bool bit(uint16_t word, unsigned n) { return (data(word) >> n) & 1; }
// Seven-bit numbers go most significant bit first (L1957-1968, L2026-2030).
unsigned msbFirst(uint16_t word) {
    unsigned v = 0;
    for (unsigned k = 0; k < 7; k++) v |= ((data(word) >> k) & 1) << (6 - k);
    return v;
}
// The identification challenge: which bit of the 7-bit randoms L and H each data bit of the two replies carries
// (L1685-1691, L1696-1702), and the code the adapter must echo, H << 9 | L << 1 (L1683).
uint16_t challengeCode(unsigned id, unsigned tmp) {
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

struct Sim {
    Pump pump[2];
    std::vector<Access> log;
    bool routed = false;
    int temps[2] = {30000, 30000};
    uint64_t now = 1000, nextStep = 1000;
    uint16_t rnd = 0x2a55;
    int failChip = -2;          // NACK writes of this chip and register while set
    uint8_t failReg = 0;
    uint64_t ioMs = 0;          // time each register transfer takes
    Session s;
    Input in;
    Output out;
    int32_t buckUA = 0;

    static Sim *of(void *ctx) { return static_cast<Sim *>(ctx); }
    static Hardware hardware(Sim *sim) {
        return {sim,
            [](void *c, unsigned chip, uint8_t reg, uint8_t *v) {
                Sim *x = of(c);
                *v = x->pump[chip].read(reg);
                x->log.push_back({x->now, int(chip), false, reg, *v});
                x->now += x->ioMs;
                return 0;
            },
            [](void *c, unsigned chip, uint8_t reg, uint8_t v) {
                Sim *x = of(c);
                x->log.push_back({x->now, int(chip), true, reg, v});
                x->now += x->ioMs;
                if (int(chip) == x->failChip && reg == x->failReg) return -5;
                x->pump[chip].write(reg, v);
                return 0;
            },
            [](void *c, unsigned chip, uint8_t reg, uint16_t *v) {
                Sim *x = of(c);
                *v = uint16_t(x->pump[chip].read(reg) | x->pump[chip].read(uint8_t(reg + 1)) << 8);
                x->log.push_back({x->now, int(chip), false, reg, *v});
                x->now += x->ioMs;
                return 0;
            },
            [](void *c, unsigned chip, uint8_t reg, uint16_t v) {
                Sim *x = of(c);
                x->log.push_back({x->now, int(chip), true, reg, v});
                x->now += x->ioMs;
                x->pump[chip].write(reg, uint8_t(v));
                x->pump[chip].write(uint8_t(reg + 1), uint8_t(v >> 8));
                return 0;
            },
            [](void *c, bool pump) {
                Sim *x = of(c);
                x->routed = pump;
                x->log.push_back({x->now, kRoute, true, 0, pump});
                return 0;
            },
            [](void *c, unsigned which, int *mc) { *mc = of(c)->temps[which]; return 0; },
            [](void *c) { return of(c)->now; },
            [](void *c) { return of(c)->rnd; }};
    }

    Sim() : s(hardware(this), {4850000, 4500000}) {
        in.want.online = true;
        in.gauge = {true, 50, 250, 3900, 500, 0};
        assert(s.probe(true, true));
        log.clear();
        stepNow();
    }
    // The charge model's side: a buck sample right after the curve, as battmgr does after the ICL = 0 ack.
    void stepNow() {
        in.want.buckUA = buckUA;   // the latest USB_CURR_NOW
        out = s.step(in);
        in.want.buckSampled = out.status.needsBuckOff && !out.status.buckReady;
        nextStep = now + (out.nextMs == 0 ? 1 : out.nextMs < 100 ? out.nextMs : 100);
    }
    void run(uint64_t ms) {
        const uint64_t end = now + ms;
        while (nextStep <= end) {
            now = nextStep > now ? nextStep : now;
            stepNow();
        }
        if (now < end) now = end;
    }
    uint16_t frame(uint8_t rx, uint8_t flags = 0x02) {
        pump[0].r[0x2e] = rx;
        pump[0].r[0x2f] = flags;
        if (s.irq(now)) stepNow();
        return uint16_t(pump[0].r[0x2c] | pump[0].r[0x2d] << 8);
    }
    uint16_t send(uint8_t rx) {   // a frame, then 20 ms of line time
        const uint16_t reply = frame(rx);
        run(20);
        return reply;
    }
    void open() {
        in.want.session = true;
        stepNow();
        run(300);   // the attach settle, then the PHY is armed
    }
    // ASK_FASTCHG sync, identification, five check frames, the model.
    uint16_t handshake(uint8_t model = 0x6c, bool echo = true) {
        assert(send(0xa8) == 0x3002);
        const unsigned id = data(send(svooc(Ident)));
        const unsigned tmp = data(send(svooc(0)));
        const uint16_t code = uint16_t(challengeCode(id, tmp) ^ (echo ? 0 : 0x0100 << 1));
        for (int shift = 12; shift >= 0; shift -= 4) send(svooc(uint8_t((code >> shift) & 0xf)));
        send(svooc(TellModel));
        send(svooc(model >> 4));
        send(svooc(model & 0xf));
        return code;
    }
    void curve() {
        send(svooc(AskBatModel));
        for (int i = 0; i < 6; i++) send(svooc(0));
    }
    // From plug-in to the primary switching under a confirmed request; the secondary shares from the next tick.
    void deliver() {
        open();
        handshake();
        flow(250);
        assert(out.status.delivering);
        curve();
        buckUA = 2000;
        stepNow();
        assert(bit(send(svooc(AskFastchg)), 0));
        pump[0].vbusMv = 2 * pump[0].vbatMv + 150;
        pump[0].ibusMa = pump[1].ibusMa = 2000;
        send(svooc(IsVbusOk));
        assert(pump[0].on());
        assert(msbFirst(send(svooc(AskCurrent))) == 61);
        flow(600);
        assert(pump[1].on());
    }
    // The adapter polls the battery voltage every 50 ms.
    void flow(uint64_t ms) {
        for (uint64_t t = 0; t < ms; t += 50) {
            frame(svooc(GetBattVol));
            run(50);
        }
    }
    void close() {
        in.want.session = false;
        stepNow();
    }
    size_t find(size_t from, int chip, uint8_t reg, const std::function<bool(uint16_t)> &match) const {
        for (size_t i = from; i < log.size(); i++)
            if (log[i].write && log[i].chip == chip && log[i].reg == reg && match(log[i].value)) return i;
        return SIZE_MAX;
    }
    unsigned routes(bool pump) const {
        unsigned n = 0;
        for (const Access &a : log) n += a.chip == kRoute && a.value == pump;
        return n;
    }
};

bool chgOff(uint16_t v) { return !(v & 0x80); }
bool chgOn(uint16_t v) { return v & 0x80; }
bool watchdogOff(uint16_t v) { return !(v & 7); }
bool zero(uint16_t v) { return !v; }

// 1. Frame codec and the challenge.
void frames() {
    Sim sim;
    sim.open();
    // L1617-1621: the SVOOC-framed reply to the 0xA8 sync is 0x3002 (no allow bit, R_L 0x06 of L395).
    uint16_t r = sim.send(0xa8);
    assert(r == 0x3002 && head(r) == 1 && !bit(r, 0));
    // L252, L1904-1911: before the allow bit IS_VBUS_OK answers "high", the SVOOC predata word 0x2002.
    assert(sim.send(svooc(IsVbusOk)) == 0x2002);
    // L1714-1716, L1683-1702: random 0x2a55 gives L 0x55, H 0x2a; the two replies carry 0x4b and 0x4a, the code
    // to echo is 0x54aa.
    sim.send(0xa8);
    const unsigned id = data(sim.send(svooc(Ident))), tmp = data(sim.send(svooc(0)));
    assert(id == 0x4b && tmp == 0x4a && challengeCode(id, tmp) == 0x54aa);
    for (unsigned n : {0x5u, 0x4u, 0xau, 0xau}) sim.send(svooc(uint8_t(n)));
    sim.send(svooc(TellModel));
    sim.send(svooc(6));
    sim.send(svooc(0xc));
    // L2015-2030: GET_BATT_VOL sends (Vbat - 3404) / 10 from the pump's REG1B, at most 125.
    sim.pump[0].vbatMv = 4000;
    assert(msbFirst(sim.frame(svooc(GetBattVol))) == 59);
    sim.pump[0].vbatMv = 4800;
    assert(msbFirst(sim.frame(svooc(GetBattVol))) == 125);
    sim.pump[0].vbatMv = 3900;
    sim.flow(250);
    assert(sim.out.status.delivering);   // the echoed code matched (L1749-1750)

    Sim bad;
    bad.open();
    bad.handshake(0x6c, false);   // L1748-1749: a code differing in a compared bit (mask 0xfefe) fails the check
    bad.flow(250);
    assert(!bad.out.status.delivering && bad.out.status.end == PumpStatus::Running);
}

// 2. Original adapter: the handshake to the pump switching.
void handshake() {
    Sim sim;
    sim.open();
    // L850-888 and L903-913 at arm time: thresholds from the board (VBAT_OVP 4.85 V -> 0x36, IBUS_OCP 4.5 A -> 0x1b,
    // L1962-1972), then the VOOC engine on (L2525) last.
    auto is = [](uint16_t want) { return [want](uint16_t v) { return v == want; }; };
    const size_t route = sim.find(0, kRoute, 0, is(1));
    const size_t reset = sim.find(0, 0, 0x07, [](uint16_t v) { return bool(v & 0x40); });
    size_t at = reset;
    for (auto [reg, v] : std::vector<std::pair<uint8_t, uint16_t>>{
             {0x11, 0x00}, {0x02, 0x01}, {0x04, 0x50}, {0x00, 0x36}, {0x05, 0x1b}, {0x01, 0xbf}, {0x2b, 0x00}}) {
        at = sim.find(at, 0, reg, is(v));
        assert(at != SIZE_MAX);
    }
    const size_t vooc = sim.find(at, 0, 0x2b, is(0x81));
    // L2517-2525: D+/D- to the pump before the PHY is set up.
    assert(route < reset && vooc != SIZE_MAX && sim.routed && sim.routes(true) == 1);
    sim.handshake();
    assert(!sim.out.status.delivering);
    sim.flow(250);
    // L2694-2722: identified, gauge and curve fine: deliver, but the buck stays until the curve went out.
    assert(sim.out.status.delivering && !sim.out.status.needsBuckOff && sim.out.status.responded);
    sim.send(svooc(AskBatModel));
    for (int i = 0; i < 5; i++) sim.send(svooc(0));
    assert(!sim.out.status.needsBuckOff);
    sim.pump[0].r[0x2e] = svooc(0);
    sim.pump[0].r[0x2f] = 0x02;
    assert(sim.s.irq(sim.now));   // L2119-2120: the last row asks for the buck now
    sim.stepNow();
    assert(sim.out.status.needsBuckOff && !sim.out.status.buckReady);
    // L1656, L2121-2125: no allow bit until a buck sample of at most 3 mA (L3359-3362).
    sim.buckUA = 50000;
    sim.stepNow();
    assert(!bit(sim.send(svooc(AskFastchg)), 0) && !sim.out.status.buckReady);
    sim.buckUA = 2000;
    sim.stepNow();
    assert(sim.out.status.buckReady);
    const size_t before = sim.log.size();
    const uint16_t allow = sim.send(svooc(AskFastchg));
    assert(allow == 0x7002 && bit(allow, 0));
    assert(sim.find(before, 0, 0x31, is(0x2002)) != SIZE_MAX);   // L2124
    // L1877-1885: below 2 * Vbat + 100 mV "low" and the pump stays off.
    assert(bit(sim.send(svooc(IsVbusOk)), 2) && !sim.pump[0].on());
    sim.pump[0].vbusMv = 2 * sim.pump[0].vbatMv + 150;
    const size_t normal = sim.log.size();
    const uint16_t ok = sim.send(svooc(IsVbusOk));
    assert(bit(ok, 1) && bit(ok, 2) && !bit(ok, 0));
    // L1933-1938: watchdog 0x13, REG0F drained, CHG_EN, in this order and only now.
    const size_t wd = sim.find(normal, 0, 0x09, is(0x13)), en = sim.find(normal, 0, 0x07, chgOn);
    assert(wd != SIZE_MAX && en != SIZE_MAX && wd < en && sim.find(0, 0, 0x07, chgOn) == en);
    bool drained = false;
    for (size_t i = wd; i < en; i++) drained |= !sim.log[i].write && sim.log[i].chip == 0 && sim.log[i].reg == 0x0f;
    assert(drained);
    // L2228-2277, L45-59 of the envelope: 50 %, 25 C, 3.9 V starts on the 6.1 A row; a 67 W adapter is capped at 61.
    assert(msbFirst(sim.send(svooc(AskCurrent))) == 61);
}

// 3. Not an SVOOC charger: one window, then D+/D- back to the SoC.
void notSvooc() {
    Sim sim;
    const uint64_t opened = sim.now;
    sim.open();
    assert(sim.routed);
    while (sim.out.status.end == PumpStatus::Running) sim.run(10);
    // L2739, L2873, L2644-2658, L2690: armed 300 ms after the open, 4 s window, declined at the first tick after it.
    assert(sim.out.status.end == PumpStatus::Declined && !strcmp(sim.s.lastExit, "no-vooc-response"));
    assert(sim.now - opened >= 4300 && sim.now - opened <= 4310 + 250);
    assert(!sim.routed && sim.routes(true) == 1 && sim.routes(false) == 1);
    sim.close();
    assert(sim.out.status.end == PumpStatus::Declined && !sim.routed);   // kept after the close
}

// 4. A slow adapter that showed a VOOC frame: three more windows (L85-88, L2640-2669).
void slowAdapter() {
    Sim sim;
    const uint64_t opened = sim.now;
    sim.open();
    sim.send(0xa8);
    while (sim.out.status.end == PumpStatus::Running) sim.run(10);
    assert(sim.out.status.end == PumpStatus::Declined && sim.routes(true) == 4);
    assert(sim.now - opened >= 300 + 4 * 4000 && sim.now - opened <= 300 + 4 * 4000 + 260);
    assert(sim.out.status.responded);
}

// 5. In delivery: frame gap, quick failures, leg current, the secondary.
void delivering() {
    {   // L374, L2812-2816, L2990-2994: a gap over 200 ms re-handshakes; L372, L2605-2606: the fifth gives up.
        Sim sim;
        sim.deliver();
        sim.run(100);   // 150 ms since the last frame
        sim.flow(100);
        assert(sim.out.status.delivering && sim.s.rehandshakes == 0);
        sim.run(460);   // the gap is seen by the next 250 ms monitor tick
        assert(sim.s.rehandshakes == 1 && !strcmp(sim.s.lastRetry, "frame-timeout"));
        assert(!sim.out.status.delivering && sim.out.status.end == PumpStatus::Running);
        assert(!sim.pump[0].on() && !sim.pump[1].on() && sim.routed && sim.routes(true) == 2);
        for (unsigned n = 2; n <= 5; n++) {
            sim.handshake();
            sim.flow(250);
            assert(sim.out.status.delivering);
            sim.run(460);
            if (n < 5) assert(sim.s.rehandshakes == n);
        }
        assert(sim.out.status.end == PumpStatus::Failed && !strcmp(sim.s.lastExit, "retry-exhausted"));
        assert(sim.s.rehandshakes == 4 && !sim.routed && !sim.pump[0].on());
    }
    {   // L2766-2783: three 100 ms samples of one leg over 4.5 A cap the code at 30.
        Sim sim;
        sim.deliver();
        sim.pump[0].ibusMa = 4600;
        sim.flow(100);
        assert(msbFirst(sim.frame(svooc(AskCurrent))) == 61);
        sim.flow(300);
        assert(msbFirst(sim.frame(svooc(AskCurrent))) == 30);
        assert(sim.out.status.delivering);
    }
    {   // L355-356, L3079-3108, L2821-2834: secondary on above 1400 mA, off after four 1 s observations below 1100 mA.
        Sim sim;
        sim.open();
        sim.handshake();
        sim.flow(250);
        sim.curve();
        sim.buckUA = 0;
        sim.stepNow();
        sim.send(svooc(AskFastchg));
        sim.pump[0].vbusMv = 2 * sim.pump[0].vbatMv + 150;
        sim.pump[0].ibusMa = 1300;
        sim.send(svooc(IsVbusOk));
        sim.frame(svooc(AskCurrent));
        sim.flow(1000);
        assert(sim.pump[0].on() && !sim.pump[1].on());
        sim.pump[0].ibusMa = sim.pump[1].ibusMa = 1500;
        sim.flow(300);
        assert(sim.pump[1].on() && sim.pump[1].r[0x09] == 0x13);
        sim.flow(500);
        sim.pump[0].ibusMa = sim.pump[1].ibusMa = 500;
        uint64_t low = sim.now;
        while (sim.pump[1].on()) sim.flow(50);
        assert(sim.now - low >= 3000 && sim.now - low <= 4300);
        assert(sim.pump[1].r[0x07] == 0x01 && sim.pump[0].on() && sim.out.status.delivering);
    }
}

// 6. Full: the three ways out to the buck tail, and the exit order (L2564-2575, L1451-1471, L964-1017).
void full() {
    struct Way { const char *exit; int cpMv, gaugeMv, gaugeMa; uint64_t within; };
    const Way ways[] = {
        {"buck-tail", 4300, 4600, 3000, 300},         // L2946-2952: gauge at the 4600 mV battery OVP
        {"cp-voltage-full", 4560, 4400, 3000, 4000},  // L2963-2971: pump Vbat over 4550 mV six times 500 ms apart
        {"low-current-full", 4500, 4548, 1500, 8500}, // L2967-2971, LCF region 25 C: <= 1950 mA at >= 4545 mV, 7 s
    };
    for (const Way &w : ways) {
        Sim sim;
        sim.deliver();
        sim.pump[0].vbatMv = w.cpMv;
        sim.pump[0].vbusMv = 2 * w.cpMv + 150;
        sim.in.gauge.mv = w.gaugeMv;
        sim.in.gauge.ma = w.gaugeMa;
        const size_t from = sim.log.size();
        const uint64_t t0 = sim.now;
        while (sim.out.status.end == PumpStatus::Running && sim.now - t0 < 10000) sim.flow(50);
        assert(sim.out.status.end == PumpStatus::Tail && !strcmp(sim.s.lastExit, w.exit));
        assert(sim.now - t0 <= w.within);
        const size_t m = sim.find(from, 0, 0x07, chgOff), s = sim.find(from, 1, 0x07, chgOff);
        const size_t wd = sim.find(m, 0, 0x09, watchdogOff), adc = sim.find(m, 0, 0x11, zero);
        const size_t vooc = sim.find(m, 0, 0x2b, zero), route = sim.find(from, kRoute, 0, zero);
        assert(m < s && s < wd && wd < adc && adc < vooc && vooc < route && route != SIZE_MAX);
        assert(!sim.pump[0].on() && !sim.pump[1].on() && !sim.routed && !sim.out.status.delivering);
    }
}

// 7. Protections.
void protections() {
    {   // L420-425, L3214-3228: 80 C at entry trips on the third check 10 ms apart, then a recheck every 10 s;
        // no session while tripped.
        Sim sim;
        sim.temps[1] = 80000;
        sim.in.want.online = false;
        sim.s.detached();
        sim.stepNow();
        sim.in.want.online = true;
        sim.stepNow();
        assert(sim.out.nextMs == 10 && sim.out.status.blocked);
        sim.now += 10;
        sim.stepNow();
        assert(sim.out.nextMs == 10);
        sim.now += 10;
        sim.stepNow();
        assert(sim.out.nextMs == 10000 && sim.out.status.blocked);
        sim.in.want.session = true;
        sim.stepNow();
        assert(sim.out.status.end == PumpStatus::Failed && !sim.routed && sim.routes(true) == 0);
        sim.temps[1] = 30000;
        sim.now += 9990;
        sim.stepNow();
        assert(sim.out.status.blocked);
        sim.now += 10;
        sim.stepNow();
        assert(!sim.out.status.blocked);
    }
    {   // In delivery the tenth hot sample 800 ms apart trips and the pumps stop.
        Sim sim;
        sim.deliver();
        sim.temps[0] = 80000;
        const uint64_t t0 = sim.now;
        while (sim.out.status.end == PumpStatus::Running) sim.flow(50);
        assert(sim.now - t0 >= 9 * 800 && sim.now - t0 <= 10 * 800 + 100);
        assert(sim.out.status.end == PumpStatus::Failed && sim.out.status.blocked &&
               !strcmp(sim.s.lastExit, "connector-hot") && !sim.pump[0].on() && !sim.routed);
    }
    // L338-342, L2938-2945: pump Vbat >= 4800 mV, bus >= 8 A or battery > 13.6 A on two ticks in a row.
    for (int which = 0; which < 3; which++) {
        Sim sim;
        sim.deliver();
        if (which == 0) sim.pump[0].vbatMv = 4800;
        if (which == 1) sim.pump[0].ibusMa = sim.pump[1].ibusMa = 4100;
        if (which == 2) sim.in.gauge.ma = 13700;
        sim.flow(250);
        assert(sim.out.status.end == PumpStatus::Running);
        sim.flow(300);
        assert(sim.out.status.end == PumpStatus::Failed && !strcmp(sim.s.lastExit, "adc-limit-or-io"));
        assert(!sim.pump[0].on() && !sim.routed && !sim.out.status.faulted);
    }
    {   // L621-631, L1244-1254, L1451-1471: a stop write without an answer leaves both chips alone for 1 s.
        Sim sim;
        sim.deliver();
        sim.failChip = 0;
        sim.failReg = 0x07;
        sim.pump[0].vbatMv = 4800;
        sim.flow(500);
        assert(sim.out.status.end == PumpStatus::Running && sim.routed);   // ended, the stop not yet confirmed
        uint64_t failed = 0;
        for (const Access &a : sim.log)
            if (a.write && a.chip == 0 && a.reg == 0x07) failed = a.t;
        sim.flow(200);   // frames during the fence
        sim.close();
        assert(sim.out.status.end == PumpStatus::Running && sim.out.nextMs > 0);
        sim.failChip = -2;
        while (sim.out.status.end == PumpStatus::Running) sim.run(1);
        for (const Access &a : sim.log) assert(a.t <= failed || a.t > failed + 1000);
        assert(sim.out.status.end == PumpStatus::Failed && !sim.routed && sim.now >= failed + 1001);
    }
}

// 8. Unplug while delivering (L3330-3349, the serial stop before it).
void unplug() {
    Sim sim;
    sim.deliver();
    assert(sim.out.status.responded);
    sim.in.want.online = false;
    sim.in.want.session = false;
    assert(sim.s.detached() == 0);
    sim.stepNow();
    const PumpStatus &st = sim.out.status;
    assert(!sim.pump[0].on() && !sim.pump[1].on() && !sim.routed && sim.pump[0].r[0x2b] == 0);
    assert(!st.responded && !st.delivering && !st.needsBuckOff && !st.faulted && st.end == PumpStatus::Idle);
    assert(st.blocked && sim.s.rehandshakes == 0);   // a new plug passes the connector checks again
}

// 9. The result of a session stays after the model closes it, until the next open or detached().
void retention() {
    Sim sim;
    sim.open();
    while (sim.out.status.end == PumpStatus::Running) sim.run(10);
    sim.close();
    sim.run(1000);
    assert(sim.out.status.end == PumpStatus::Declined);
    sim.in.want.session = true;
    sim.stepNow();
    assert(sim.out.status.end == PumpStatus::Running);   // the next open clears it
    sim.close();
    assert(sim.out.status.end == PumpStatus::Idle);      // closed by the model before a result

    Sim tail;
    tail.deliver();
    tail.in.gauge.mv = 4600;
    while (tail.out.status.end == PumpStatus::Running) tail.flow(50);
    tail.close();
    tail.run(1000);
    assert(tail.out.status.end == PumpStatus::Tail && !tail.routed);
    assert(tail.s.detached() == 0);
    tail.stepNow();
    assert(tail.out.status.end == PumpStatus::Idle);
}

// 10. A new attachment from the model detaches first (L3330-3349 after the serial stop of battmgr's offline); with
// the stop unanswered it waits out the fence and nothing else runs meanwhile.
void attachment() {
    Sim sim;
    sim.deliver();
    sim.failChip = 0;
    sim.failReg = 0x07;
    sim.in.want.session = false;
    sim.in.want.attachment++;
    sim.stepNow();
    assert(sim.out.status.end == PumpStatus::Running && sim.routed && sim.out.nextMs == 1001);
    assert(!sim.out.status.responded && sim.out.status.blocked);
    sim.failChip = -2;
    sim.run(1000);
    assert(sim.out.status.end == PumpStatus::Running && sim.routed && sim.out.status.blocked);
    sim.run(1);
    assert(sim.out.status.end == PumpStatus::Idle && !sim.routed && !sim.pump[0].on() && !sim.pump[1].on());
    assert(!sim.out.status.blocked && sim.s.rehandshakes == 0);   // the monitor restarted after the detach
    sim.open();
    assert(sim.routed && sim.routes(true) == 2);
}

// 11. A gauge reading older than 1 s is a failed read (L2946-2955): the stale 4600 mV is not a buck-tail exit.
void staleGauge() {
    Sim sim;
    sim.deliver();
    sim.in.gauge.ageMs = 1000;
    sim.flow(500);
    assert(sim.out.status.delivering);
    sim.in.gauge.mv = 4600;
    sim.in.gauge.ageMs = 1001;
    sim.flow(300);
    assert(sim.out.status.end == PumpStatus::Failed && !strcmp(sim.s.lastExit, "cell-envelope-or-adc"));
    assert(!sim.pump[0].on() && !sim.routed);
}

// 12. The device-tree range checks of the probe (L3962-3973): an invalid value, zero included, fails before any
// chip access.
void config() {
    Sim sim;
    const Session::Config bad[] = {{}, {3475000, 4500000}, {5100000, 4500000}, {4860000, 4500000},
                                   {4850000, 900000}, {4850000, 6000000}, {4850000, 4400000}};
    for (const Session::Config &c : bad) {
        Session s(Sim::hardware(&sim), c);
        sim.log.clear();
        assert(!s.probe(true, true) && sim.log.empty());
        Input in;
        assert(!s.step(in).status.ready);
    }
    for (const Session::Config &c : {Session::Config{3500000, 1200000}, Session::Config{5075000, 5700000}}) {
        Session s(Sim::hardware(&sim), c);
        assert(s.probe(true, true));
    }
}

// 13. The fence after an unanswered stop counts from the last transfer (L1244-1254), and a session that ended
// itself completes the stop at the fence end without the model closing it; frames meanwhile touch nothing.
void fence() {
    Sim sim;
    sim.deliver();
    sim.ioMs = 1;
    sim.failChip = 0;
    sim.failReg = 0x07;
    sim.pump[0].vbatMv = 4800;
    const size_t from = sim.log.size();
    while (sim.find(from, 0, 0x07, chgOff) == SIZE_MAX) sim.flow(50);
    const uint64_t offAt = sim.log.back().t + sim.ioMs + 1001;
    assert(sim.out.status.end == PumpStatus::Running && sim.routed && !strcmp(sim.s.lastExit, "adc-limit-or-io"));
    sim.failChip = -2;
    const size_t quiet = sim.log.size();
    while (sim.now + 60 < offAt) sim.flow(50);
    sim.run(offAt - 1 - sim.now);
    assert(sim.log.size() == quiet && sim.nextStep == offAt);
    sim.now = offAt;
    sim.pump[0].r[0x2e] = svooc(GetBattVol);
    sim.pump[0].r[0x2f] = 0x02;
    assert(!sim.s.irq(sim.now) && sim.log.size() == quiet);
    sim.run(0);
    assert(sim.log[quiet].t == offAt && sim.in.want.session);
    assert(sim.out.status.end == PumpStatus::Failed && !sim.routed && !sim.pump[0].on());
}
}  // namespace

int main() {
    frames();
    handshake();
    notSvooc();
    slowAdapter();
    delivering();
    full();
    protections();
    unplug();
    retention();
    attachment();
    staleGauge();
    config();
    fence();
    puts("pump session: 13 scenarios ok");
}

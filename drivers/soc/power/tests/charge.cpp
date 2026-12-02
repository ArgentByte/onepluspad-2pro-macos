// SPDX-License-Identifier: BSD-2-Clause-Patent
// Charge model scenarios against a scripted charger firmware. Build:
// c++ -std=c++17 -fsanitize=address,undefined -I.. -I../protocol charge.cpp
#include "ChargeModel.h"
#include "UsbcPan.h"
#include "BatteryText.h"
#include <assert.h>
#include <stdio.h>
#include <vector>
using namespace erhaipower;

static uint32_t fixed(uint32_t mv, uint32_t ma) { return (mv / 50) << 10 | ma / 10; }

struct Sim {
    ChargeModel m;
    Facts f;
    uint64_t now = 1000;
    std::vector<Write> log;
    std::vector<int> results;     // firmware answers for the next writes, 0 when empty
    int reject = -1;              // a lever the firmware always refuses

    Sim() {
        f.battery.known = true; f.battery.mv = 4000; f.battery.ma = 1000; f.battery.temp = 250;
        f.battery.capacity = 5000; f.battery.cycles = 10; f.battery.qualified = true;
        f.battery.fccKnown = f.battery.fccMaxKnown = f.battery.enableKnown = true;
        f.battery.fccUA = 4000000; f.battery.fccMaxUA = 6000000; f.battery.enable = 1;
        f.usb.known = f.usb.online = true; f.usb.vbusUV = 5000000; f.usb.adapterType = 17; f.usb.iclUA = 1500000;
        f.port.known = f.port.connected = f.port.sink = f.port.pd = true;
        f.port.pdos = 2; f.port.pdo[0] = fixed(5000, 3000); f.port.pdo[1] = fixed(9000, 5000);
    }
    void dcp() { f.usb.adapterType = 2; f.port.pd = false; f.port.pdos = 0; }
    bool step() {
        const Write w = m.decide(f, now);
        if (!w.valid) return false;
        log.push_back(w);
        int r = w.lever == reject ? 7 : 0;
        if (!results.empty()) { r = results.front(); results.erase(results.begin()); }
        m.ack(r, now);
        if (!r && w.lever == Icl) f.usb.iclUA = w.value;
        if (!r && w.lever == Fcc) f.battery.fccUA = w.value;
        if (!r && w.lever == ChgEn) f.battery.enable = w.value;
        now += 50;
        return true;
    }
    // Decisions until nothing is left to write, then the 4 s refresh.
    void tick() { while (step()) {} now += 4000; }
    void run(uint64_t ms) { const uint64_t end = now + ms; while (now < end) tick(); }
    size_t mark() const { return log.size(); }
    int find(Lever l, uint32_t v, size_t from = 0) const {
        for (size_t i = from; i < log.size(); ++i) if (log[i].lever == l && log[i].value == v) return int(i);
        return -1;
    }
    unsigned count(Lever l, size_t from = 0) const {
        unsigned n = 0;
        for (size_t i = from; i < log.size(); ++i) n += log[i].lever == l;
        return n;
    }
    int lastEnable() const {
        for (size_t i = log.size(); i--;) if (log[i].lever == ChgEn) return int(log[i].value);
        return -1;
    }
    void raise() {
        tick();
        assert(find(Icl, 500000) >= 0 && find(Pdo, 9000) > find(Icl, 500000));
        f.usb.vbusUV = 9000000; tick();
    }
};

int main() {
    { // Property 6 may report SDP; property 7 says PD_SDP and UCSI has a fixed 9 V object.
        Sim s; s.tick();
        const int fv = s.find(Fv, 4490), limit = s.find(Icl, 500000), pdo = s.find(Pdo, 9000);
        assert(s.find(ChgEn, 0) == 0 && fv > 0 && s.find(ChgEn, 1) > fv);   // off, FV, on
        assert(limit > 0 && pdo > limit && s.count(Aicl) == 0 && s.count(Fcc) == 0);
        size_t at = s.mark();
        s.f.usb.vbusUV = 9000000; s.tick();
        assert(s.find(Icl, 3000000, at) >= 0);                        // min(5 A PDO, 3 A board)
        assert(s.find(Fcc, 6000000, at) >= 0);                        // min(property 11, 2 x 6.1 A curve)
        assert(s.m.raised(s.f));
        at = s.mark(); s.run(60000); assert(s.mark() == at);           // steady: nothing more
    }
    { // UCSI goes stale or loses its source list during the raise: no rollback.
        Sim s; s.tick(); size_t at = s.mark();
        s.f.port.known = false; s.run(8000);
        s.f.usb.vbusUV = 9000000; s.tick();
        assert(s.find(Icl, 3000000, at) >= 0);
        s.f.port.known = true; s.f.port.pdos = 0; s.run(8000);
        s.f.port.pdos = 2; s.run(8000);
        assert(s.find(Pdo, 5000) < 0 && s.count(Icl, at) == 1 && s.m.raised(s.f));
    }
    { // VBUS does not rise within 15 s: back to 5 V, back off, try again.
        Sim s; s.tick(); size_t at = s.mark();
        s.run(12000); assert(s.mark() == at);
        s.run(8000);
        const int five = s.find(Pdo, 5000, at), restore = s.find(Icl, 1500000, at);
        assert(five >= 0 && restore > five);
        at = s.mark(); s.run(4000); assert(s.mark() == at);            // 15 s backoff
        s.run(8000); assert(s.find(Icl, 500000, at) >= 0 && s.find(Pdo, 9000, at) >= 0);
        at = s.mark(); s.run(16000); assert(s.find(Pdo, 5000, at) >= 0);
        at = s.mark(); s.run(24000); assert(s.find(Pdo, 9000, at) < 0); // second failure: 30 s
        s.run(12000); assert(s.find(Pdo, 9000, at) >= 0);
        // A success clears the backoff: the next failure waits 15 s again.
        s.f.usb.vbusUV = 9000000; s.tick(); s.f.usb.vbusUV = 5000000; s.tick();
        at = s.mark(); s.run(12000); assert(s.find(Pdo, 9000, at) < 0);
        s.run(8000); assert(s.find(Pdo, 9000, at) >= 0);
    }
    { // VBUS at or above 11 V: standby current, 5 V, then the saved limit.
        Sim s; s.raise(); const size_t at = s.mark();
        s.f.usb.vbusUV = 11500000; s.tick();
        const int standby = s.find(Icl, 500000, at), five = s.find(Pdo, 5000, at);
        assert(standby >= 0 && five > standby && s.find(Icl, 1500000, at) < 0);
        s.f.usb.vbusUV = 5000000; s.tick();
        assert(s.find(Icl, 1500000, at) > five && s.find(Fcc, 4000000, at) >= 0);
    }
    { // Computer port: one AICL rerun, never ICL or PDO; not before APSD named it.
        Sim s; s.f.usb.adapterType = 0; s.f.port.pd = false; s.f.port.pdos = 0;
        s.run(12000); assert(s.count(Aicl) == 0);
        s.f.usb.adapterType = 1; s.run(60000);
        assert(s.count(Aicl) == 1 && s.count(Icl) == 0 && s.count(Pdo) == 0);
        Sim c; c.f.usb.adapterType = 3; c.f.port.known = false; c.run(20000);
        assert(c.count(Aicl) == 1 && c.count(Icl) == 0 && c.count(Pdo) == 0);
        Sim h; h.f.port.sink = false; h.run(20000);                    // the tablet is the host
        assert(h.mark() == 0);
    }
    { // Full above the cut-off at low current, recharge below the recharge voltage.
        Sim s; s.dcp(); s.tick();
        size_t at = s.mark();
        s.f.battery.mv = 4450; s.f.battery.ma = 500; s.f.battery.capacity = 10000;
        s.run(20000); assert(s.find(ChgEn, 0, at) < 0);
        s.run(8000); assert(s.m.full() && s.find(ChgEn, 0, at) >= 0 && s.find(SetFull, 1, at) >= 0);
        at = s.mark(); s.f.battery.ma = 0; s.f.battery.mv = 4380;
        s.run(20000); assert(s.find(ChgEn, 1, at) < 0);
        s.run(8000); assert(!s.m.full() && s.find(ChgEn, 1, at) >= 0 && s.find(SetFull, 0, at) >= 0);
    }
    { // Leaving the warm region raises FV: off, FV, on.
        Sim s; s.f.battery.temp = 460; s.tick();
        assert(s.find(Fv, 4130) >= 0);
        const size_t at = s.mark(); s.f.battery.temp = 300; s.tick();
        const int off = s.find(ChgEn, 0, at), fv = s.find(Fv, 4490, at), on = s.find(ChgEn, 1, at);
        assert(off >= 0 && fv > off && on > fv);
        // A warm cell above the new FV: FV stays, charging stays off.
        Sim w; w.tick(); const size_t from = w.mark();
        w.f.battery.temp = 460; w.f.battery.mv = 4300; w.tick();
        assert(w.find(ChgEn, 0, from) >= 0 && w.find(Fv, 4130, from) < 0 && w.find(ChgEn, 1, from) < 0);
    }
    { // Cell over-voltage stops charging and the raised input until 4.4 V.
        Sim s; s.raise(); size_t at = s.mark();
        s.f.battery.mv = 4610; s.tick(); assert(s.find(ChgEn, 0, at) >= 0 && s.find(Pdo, 5000, at) >= 0);
        at = s.mark(); s.f.usb.vbusUV = 5000000; s.f.battery.mv = 4450; s.run(8000); assert(s.find(ChgEn, 1, at) < 0);
        s.f.battery.mv = 4390; s.tick(); assert(s.find(ChgEn, 1, at) >= 0 && s.find(Pdo, 9000, at) >= 0);
    }
    { // A firmware timer stopped charging: off until the next sample, on, back off.
        Sim s; s.dcp(); s.tick(); s.f.battery.ma = 0; size_t at = s.mark();
        s.run(56000); assert(s.find(ChgEn, 0, at) < 0);
        s.run(12000); const int off = s.find(ChgEn, 0, at);
        assert(off >= 0 && s.find(ChgEn, 1, size_t(off)) > off && s.m.cell.rearms == 1);
        at = s.mark(); s.run(100000); assert(s.find(ChgEn, 0, at) < 0); // 120 s on the second
        s.run(30000); assert(s.find(ChgEn, 0, at) >= 0 && s.m.cell.rearms == 2);
        at = s.mark(); s.f.battery.ma = 800; s.run(300000); assert(s.find(ChgEn, 0, at) < 0);
    }
    { // 80 % stop, 75 % resume, and the input stays at 9 V meanwhile.
        Sim s; s.raise(); s.f.limit = 80; size_t at = s.mark();
        s.f.battery.capacity = 8000; s.tick(); assert(s.find(ChgEn, 0, at) >= 0);
        s.f.battery.capacity = 7600; s.run(20000); assert(s.find(ChgEn, 1, at) < 0);
        s.f.battery.capacity = 7499; s.tick(); assert(s.find(ChgEn, 1, at) >= 0);
        assert(s.find(Pdo, 5000) < 0 && s.count(Pdo) == 1 && s.m.raised(s.f));
    }
    { // The 48 h charge time stops while held and starts over on resume.
        Sim s; s.dcp(); s.f.battery.ma = 800; s.run(47 * 3600000ull);
        assert(s.lastEnable() == 1);
        s.run(2 * 3600000ull); assert(s.lastEnable() == 0);             // vendor limit without a hold
        Sim h; h.dcp(); h.f.battery.ma = 800; h.f.limit = 80; h.f.battery.capacity = 8000;
        h.run(50 * 3600000ull); assert(h.lastEnable() == 0);
        h.f.battery.capacity = 7400; h.run(3600000); assert(h.lastEnable() == 1);
    }
    { // A refused input write never holds back charging; it is retried every 4 s.
        Sim s; s.reject = Icl; s.run(20000);
        assert(s.lastEnable() == 1 && s.count(Icl) >= 4 && s.count(Icl) <= 6 && s.count(Pdo) == 0);
        Sim l; l.results = {0, 0, 0, 0, -60}; l.tick();                 // the final enable timed out
        assert(l.log[4].lever == ChgEn && l.find(Pdo, 9000) > 4 && l.count(ChgEn) == 2);
        l.tick(); assert(l.lastEnable() == 1 && l.count(ChgEn) == 4);   // unknown: off, then on
    }
    { // A charger the firmware turned back on against a stop is stopped again, once per cell period.
        Sim s; s.dcp(); s.f.limit = 80; s.f.battery.capacity = 8500; s.tick();
        assert(s.lastEnable() == 0); size_t at = s.mark();
        s.f.battery.enable = 1; s.step(); assert(s.mark() == at + 1 && s.log[at].lever == ChgEn && !s.log[at].value);
        s.f.battery.enable = 1; assert(!s.step());                      // an overriding firmware: no write loop
        s.now += 4000; assert(s.step() && s.lastEnable() == 0);
    }
    { // A firmware that stops by itself is not fought through the readback; an unwritten FCC is never touched.
        Sim s; s.dcp(); s.tick(); size_t at = s.mark();
        s.f.battery.enable = 0; s.tick(); assert(s.mark() == at);
        s.f.battery.fccUA = 3000000; s.tick(); assert(s.mark() == at);
    }
    { // No usable cell sample: charging off at the normal FV until there is one.
        Sim s; s.dcp(); s.tick(); size_t at = s.mark();
        s.f.battery.known = false; s.tick(); assert(s.lastEnable() == 0 && s.find(Fv, 4490, at) < 0);
        s.f.battery.known = true; s.tick(); assert(s.lastEnable() == 1);
    }
    { // A new transport loses every acknowledgement: everything again.
        Sim s; s.raise(); s.m.transportReset(); const size_t at = s.mark(); s.tick();
        const int off = s.find(ChgEn, 0, at), on = s.find(ChgEn, 1, at);
        assert(off == int(at) && s.find(Fv, 4490, at) > off && on > s.find(Fv, 4490, at) &&
               s.find(Icl, 3000000, at) > on && s.find(Pdo, 9000, at) > on);
    }
    { // Removal: withdraw the cell decisions, restore the input votes, start over.
        Sim s; s.raise(); size_t at = s.mark();
        s.f.usb.online = false; s.f.usb.vbusUV = 0; s.f.port.connected = false; s.tick();
        assert(s.find(Fv, 4490, at) >= 0 && s.find(Fcc, 4000000, at) >= 0 && s.find(ChgEn, 1, at) > s.find(Fv, 4490, at) &&
               s.find(Icl, 1500000, at) >= 0 && s.find(Pdo, 5000, at) >= 0);
        at = s.mark(); s.run(20000); assert(s.mark() == at);
        s.f.usb.online = true; s.f.usb.vbusUV = 5000000; s.f.usb.adapterType = 1;
        s.f.port.connected = true; s.f.port.pd = false; s.f.port.pdos = 0; s.run(20000);
        assert(s.find(ChgEn, 0, at) == int(at) && s.find(Fv, 4490, at) > int(at) && s.lastEnable() == 1);
        assert(s.count(Aicl, at) == 1 && s.count(Icl, at) == 0 && s.count(Pdo, at) == 0);
    }
    UsbcPanState pan = {1, 0, 0, 0}; uint8_t wire[32] = {};
    assert(usbc_pan_next(&pan, wire) == 24);
    pbat_put32(wire, USBC_PAN_OWNER); pbat_put32(wire + 4, 2); pbat_put32(wire + 8, 0x16);
    assert(usbc_pan_receive(&pan, wire, 32) == UsbcPanNotified);
    puts("PASS: source paths, 9 V fallback and backoff, cell supervision, hold, refused and lost writes, readback, transport and removal");
}

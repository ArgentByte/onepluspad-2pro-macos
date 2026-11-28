// SPDX-License-Identifier: GPL-2.0-only
// Protocol layout: Linux oneplus-pogo-keyboard.c, erhai-v0.12.2,
// pogo_kb_report_touchpad and pogo_kb_rx_frame.
#include "../TrackpadGestures.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
#include <vector>

static std::vector<uint8_t> wire(std::initializer_list<uint8_t> payload) {
    std::vector<uint8_t> f={0xf1,0xa1,0xa2,3,uint8_t(payload.size())};
    f.insert(f.end(),payload);
    auto crc=erhaiwire::crc16(f.data(),f.size());
    f.insert(f.end(),{uint8_t(crc>>8),uint8_t(crc),0xfe,0xaa,0xaa,0xaa,0xaa});
    f.insert(f.begin(),8,0x55);
    return f;
}
int main() {
    erhaiwire::Parser parser{};
    erhaiwire::TrackpadGestures g{};
    auto feed=[&](const std::vector<uint8_t> &f,bool enabled=true) {
        unsigned received=0;
        erhaiwire::TrackpadGestures::Output out;
        for(auto b:f)if(parser.push(b)) {
            ++received;
            assert(parser.frame[3]==3);
            out=g.update(parser.frame+5,parser.frame[4],1000,enabled);
        }
        assert(received==1 && out.valid);
        return out;
    };
    // One changed slot, not a full five-slot snapshot; x=500, y=500.
    auto first=wire({0x02,0xf4,1,0xf4,1,1,0});
    auto moved=wire({0x02,0x58,2,0x08,2,1,0}); // x=600, y=520
    feed(first);
    auto o=feed(moved);
    assert(o.send && o.mouse[1]==100 && o.mouse[2]==0 && o.mouse[3]==20);
    // No changed slots: physical right bit is the clickpad's left button.
    o=feed(wire({0,2}));assert(o.send && o.mouse[0]==1);
    o=feed(wire({0,0}));assert(o.send && o.mouse[0]==0);
    // Linux ignores ID 15 and accepts ID 0 twice, in wire order. Preserve
    // motion and a physical click even when another slot is unusable.
    g.release();feed(first);
    o=feed(wire({0xf2,0,0,0,0, 0x02,0x26,2,0xf4,1, 0x02,0x58,2,0x08,2,3,1}));
    assert(o.send && o.mouse[0]==1 && o.mouse[1]==100 && o.mouse[3]==20);
    g.release();feed(first,false);o=feed(moved,false);
    assert(o.send && o.mouse[1]==100); // disabling gestures preserves pointing
    auto broken=moved;broken[broken.size()-7]^=1;
    for(auto b:broken)assert(!parser.push(b));
    assert(parser.touchCrcErrors==1);
    broken=moved;broken[broken.size()-5]=0;
    for(auto b:broken)assert(!parser.push(b));
    assert(parser.touchBadTail==1);
    unsigned before=parser.touchHeaders;feed(first);
    assert(parser.touchHeaders==before+1);
    // Invalid length/count must be distinguishable from a stationary contact.
    uint8_t shortPayload[]={2,0};
    o=g.update(shortPayload,2,1100);
    assert(!o.valid && o.send && !o.mouse[0]);
    puts("touchpad wire, pointer, button, Linux slot compatibility and diagnostics PASS");
}

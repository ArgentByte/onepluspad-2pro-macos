// SPDX-License-Identifier: GPL-2.0-only
#include "../TrackpadGestures.h"
#include <cassert>
#include <initializer_list>
#include <cstdio>
using G=erhaiwire::TrackpadGestures;
static G::Output frame(G &g,unsigned n,int x,int y,int span,uint64_t ms,unsigned button=0){
    uint8_t p[27]={};
    for(unsigned i=0;i<5;++i){int px=x+int(i)*span; p[5*i]=uint8_t(i<<4)|(i<n?2:0);
        p[5*i+1]=px;p[5*i+2]=px>>8;p[5*i+3]=y;p[5*i+4]=y>>8;}
    p[25]=5;p[26]=button;return g.update(p,27,ms);
}
int main(){
    G g;frame(g,1,500,500,0,10);auto o=frame(g,0,500,500,0,100);assert(o.click==1);
    o=frame(g,1,500,500,0,200);assert(o.mouse[0]==1);
    o=frame(g,1,600,500,0,250);assert(o.mouse[0]==1 && o.mouse[1]==100);
    o=frame(g,0,600,500,0,300);assert(o.send && !o.mouse[0]);
    g.release();frame(g,2,500,500,200,400);o=frame(g,0,500,500,200,500);assert(o.click==2);
    g.release();frame(g,2,500,500,200,600);o=frame(g,2,500,650,200,650);assert(int8_t(o.mouse[5])<0 && !o.modifier);
    g.release();frame(g,2,500,500,200,700);o=frame(g,2,400,500,400,750);assert(o.modifier==8 && o.mouse[5]);
    o=frame(g,0,400,500,400,800);assert(!o.modifier && !o.mouse[0]);
    for(unsigned fingers: {3u,4u})for(unsigned direction=0;direction<4;++direction){
        g.release();frame(g,fingers,700,700,100,1000);
        o=frame(g,fingers,700+(direction==0?-400:direction==1?400:0),700+(direction==2?-400:direction==3?400:0),100,1100);
        const uint8_t keys[]={0x4f,0x50,0x52,0x51};assert(o.key==keys[direction] && o.modifier==1);
        o=frame(g,fingers,900,900,100,1150);assert(!o.key);
    }
    g.release();frame(g,4,400,500,300,1200);o=frame(g,4,700,500,100,1250);assert(o.key==0x44);
    // Mechanical drag: contact 0 is a resting thumb; contact 1 moves.
    g.release();frame(g,2,500,500,200,1300);o=frame(g,2,500,500,300,1350,1);
    assert(o.mouse[0]==1 && o.mouse[1]==100 && !o.mouse[5]);
    uint8_t invalid[1]={};o=g.update(invalid,1,1400);assert(o.send && !o.mouse[0] && !o.modifier && !g.drag);
    frame(g,1,500,500,0,1500);frame(g,0,500,500,0,1550);frame(g,1,500,500,0,1600);
    g.release();assert(!g.drag && !g.pointer.buttons && !g.count);
    puts("gesture scenarios PASS");
}

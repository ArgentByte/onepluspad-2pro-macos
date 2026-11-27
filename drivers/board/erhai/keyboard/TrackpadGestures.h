// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include "PogoProtocol.h"
namespace erhaiwire {
// All times use the UART monotonic millisecond clock. Thresholds are UI policy,
// in the cover's 23 counts/mm coordinate space, not hardware limits.
struct TrackpadGestures {
    PointerState pointer{};
    struct Output { uint8_t mouse[7]{}; bool send=false; uint8_t click=0,key=0,modifier=0; };
    unsigned count=0,peak=0,mask=0,mode=0;
    int startX=0,startY=0,startSpan=0,lastSpan=0,carry=0;
    uint64_t began=0,lastTap=0;
    bool tap=false,drag=false,haveTap=false;
    uint64_t taps=0,drags=0,rightTaps=0,scrolls=0,pinches=0,swipes=0,desktops=0;
    static int abs(int x){return x<0?-x:x;}
    void release(){pointer.release();count=peak=mask=mode=0;tap=drag=haveTap=false;carry=0;}
    Output update(const uint8_t *data,unsigned length,uint64_t now,bool enabled=true) {
        Output out;
        if(length<2 || data[length-2]>5 || 5u*data[length-2]+2>length) {
            release();out.send=true;return out;
        }
        // Validate IDs before the incremental contact decoder mutates its state.
        unsigned seen=0;
        for(unsigned i=0;i<data[length-2];++i){
            unsigned id=data[i*5]>>4;
            if(id>=5 || (seen&(1u<<id))){release();out.send=true;return out;}
            seen|=1u<<id;
        }
        const bool wasDrag=drag;
        out.send=pointer.update(data,length,out.mouse);
        const uint8_t wheel=out.mouse[5],pan=out.mouse[6];
        if(!enabled){out.send|=wasDrag;drag=tap=haveTap=false;count=peak=mode=mask=0;return out;}
        unsigned n=0;int x=0,y=0,loX=32767,hiX=0,loY=32767,hiY=0;
        for(const auto &f:pointer.finger)if(f.down){
            ++n;x+=f.x;y+=f.y;if(f.x<loX)loX=f.x;if(f.x>hiX)hiX=f.x;
            if(f.y<loY)loY=f.y;
            if(f.y>hiY)hiY=f.y;
        }
        if(n){x/=int(n);y/=int(n);}
        const int span=n?hiX-loX+hiY-loY:0;
        if(!count && n){
            began=now;peak=n;tap=true;mode=0;carry=0;startX=x;startY=y;startSpan=lastSpan=span;
            drag=n==1 && haveTap && now-lastTap<=300;haveTap=false;
            if(drag)++drags;
        } else if(n && pointer.active!=mask){
            // Contact joins/leaves rebase geometry. Never reclassify a completed gesture.
            if(n>peak)peak=n;
            startX=x;startY=y;startSpan=lastSpan=span;carry=0;
            if(n>1)drag=false;
        }
        if(pointer.buttons){tap=false;drag=false;haveTap=false;mode=3;}
        const int dx=x-startX,dy=y-startY,ds=span-startSpan;
        if(n && (abs(dx)>69 || abs(dy)>69 || abs(ds)>92))tap=false;
        if(n>=2 && !pointer.buttons && mode!=3){
            out.mouse[5]=out.mouse[6]=0;
            if(!mode && n==2 && (abs(ds)>92 || abs(dx)+abs(dy)>69))
                mode=abs(ds)>2*(abs(dx)+abs(dy))?2:1;
            if(n==2 && mode==1){
                out.mouse[5]=wheel;out.mouse[6]=pan;
                if(wheel || pan)++scrolls;
            }
            if(n==2 && mode==2){
                carry+=span-lastSpan;int steps=carry/69;carry%=69;
                if(steps){out.modifier=8;out.mouse[5]=uint8_t(steps);out.send=true;++pinches;}
            }
            if(n>=3 && mode!=4){
                if(n==4 && abs(ds)>276 && abs(ds)>2*(abs(dx)+abs(dy))){out.key=0x44;mode=4;++desktops;}
                else if(abs(dx)>276 || abs(dy)>276){
                    out.modifier=1;out.key=abs(dx)>abs(dy)?(dx<0?0x4f:0x50):(dy<0?0x52:0x51);
                    mode=4;++swipes;
                }
            }
        }
        if(drag && n==1){out.mouse[0]=1;out.send=true;tap=false;}
        if(!n && count){
            if(drag){out.mouse[0]=0;out.send=true;}
            else if(tap && now-began<=220 && mode==0){
                if(peak==1){out.click=1;++taps;lastTap=now;haveTap=true;}
                if(peak==2){out.click=2;++rightTaps;}
            }
            drag=tap=false;mode=0;
        }
        count=n;mask=pointer.active;lastSpan=span;
        return out;
    }
};
}

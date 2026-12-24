#pragma once
#include "refresh.hpp"
#include "art.hpp"

// All methods run on the display consumer. Supply a coherent copy, never a
// pointer into the producer. The caller owns the back buffer and SPI transfers.
namespace dash {
using drive::View;
using drive::Snapshot;
constexpr unsigned W=320, H=240;
enum Region : unsigned { Top=1, SpeedBand=2, Water=4, Inlet=8, All=15 };
struct Box { int x,y,w,h; };
constexpr Box boxes[]={{0,0,320,52},{0,52,320,98},{0,150,161,90},{161,150,159,90}};
enum class Owner { Commissioning, Driving, Splash, Prompt, Stop, Fault, Lockout };
struct Update {
    Snapshot data{};
    study::Preview trial{};
    Owner owner=Owner::Commissioning;
    // Increment on every ownership change, reset or session boundary, even
    // when no draw occurs between leaving and re-entering the driving page.
    uint32_t epoch=0;
    study::DisplayClock clock{};
    bool paced=false;
    void refresh(uint32_t now) {
        paced=true;
        clock.observe(trial.select(data,now),now,epoch,owner==Owner::Driving);
    }
    View view(uint32_t now) const {
        auto v=trial.select(data,now);
        return paced?clock.apply(v,now,epoch):v;
    }
};

// Adapter for already accepted r8c values. The source carries tenths of a
// degree, throttle mV and RPM. Only coolant has a qualified driving field.
inline Snapshot readB(int tenths, uint32_t at, uint32_t lifetime, bool valid) {
    Snapshot s{};
    s.ecuOnline=valid && tenths>=-300 && tenths<=1300;
    if(s.ecuOnline)
        s.coolantC={(tenths+(tenths<0?-5:5))/10,at,lifetime,true};
    return s;
}
inline int colour(const View& v) {
    return v.banner==drive::Warn?1:v.banner==drive::Hot?2:0;
}
inline unsigned changed(const View& a,const View& b) {
    unsigned mask=0;
    if(a.banner!=b.banner || a.throttle!=b.throttle) mask|=Top;
    if(a.speed!=b.speed) mask|=SpeedBand;
    if(a.coolant!=b.coolant || colour(a)!=colour(b)) mask|=Water;
    if(a.intake!=b.intake) mask|=Inlet;
    return mask; // Battery is background telemetry only.
}
struct Canvas {
    uint16_t* pixels;
    int firstRow=0; // A full-width band may start below the header.
    void fill(int x,int y,int w,int h,uint16_t c=0) {
        for(int j=y;j<y+h;++j)
            for(int i=x;i<x+w;++i) pixels[(j-firstRow)*W+i]=c;
    }
    void put(int x,int y,int id,bool transparent=false) {
        const auto& a=atlas[id];
        auto p=runs+a.start;
        int remaining=0;
        uint16_t ink=0;
        for(int j=0;j<a.h;++j) {
            uint16_t* dst=pixels+(y+j-firstRow)*W+x;
            for(int i=0;i<a.w;++i) {
                if(!remaining) {
                    const auto run=*p++;
                    remaining=run>>9;
                    ink=inks[run&511];
                }
                if(ink || !transparent) dst[i]=ink;
                --remaining;
            }
        }
    }
    void centred(int cx,int y,int id) {put(cx-atlas[id].w/2,y,id,true);}
    void header(const View& v) {
        if(v.banner!=drive::Brand) {put(0,0,Banner+int(v.banner)-1);return;}
        put(11,14,Branding);
        put(206,5,Label);
        int n=v.throttle;
        if(n==drive::missing) {put(224,30,Dashes);return;}
        int count=n==100?3:n>=10?2:1;
        int x=261+(count-2)*11;
        put(x+2,22,Percent);
        for(int j=0;j<count;++j,n/=10,x-=22)
            centred(x-11+(n%10==1),20,Pedal+n%10);
    }
    void speed(int n) {
        if(n==drive::missing) {put(0,52,NoGps);return;}
        put(228,70,Mph);
        if(n<10) centred(114,58,Speed+n);
        else if(n<100) {
            int a=Speed+n/10,b=Speed+n%10;
            // The slanted 4 and 5 carry their weight on opposite sides.
            centred(70+offset(n/10),58,a);
            centred(157+offset(n%10),58,b);
        } else {
            int a=Compact+n/100,b=Compact+n/10%10,c=Compact+n%10;
            centred(n<200?53:45,58,a);
            centred(n<200?113:115,58,b);
            centred(n<200?179:185,58,c);
        }
    }
    static int offset(int n) {return n==4?-3:n==5?2:0;}
    void degree(int offset,int n,int tint) {
        if(n==drive::missing) {put(offset+50,201,Dashes);return;}
        int value=n<0?-n:n;
        int count=(value>=100?3:value>=10?2:1)+(n<0);
        bool compact=count==3 || tint;
        int face=tint==1?Amber:tint==2?Red:compact?Narrow:Temp;
        int step=compact?30:36;
        int x=offset+57+step*(count-1)/2;
        put(offset+57+step*count/2+2,183,Unit+tint);
        for(int j=0;j<count;++j,value/=10,x-=step) {
            int id=face+value%10;
            if(j==count-1 && n<0) fill(x-11,201,22,7,tint==1?0:65535);
            else put(x-atlas[id].w/2,182,id);
        }
    }
    void paint(const View& v,unsigned mask) {
        for(unsigned i=0;i<4;++i) if(mask&(1u<<i)) {
            const auto& b=boxes[i];
            fill(b.x,b.y,b.w,b.h);
        }
        if(mask&Top) header(v);
        if(mask&SpeedBand) speed(v.speed);
        if(mask&Water) {
            int tint=colour(v);
            fill(10,150,151,2,65535);
            if(tint) fill(0,153,159,87,tint==1?0xfde3:0xd883);
            else fill(159,160,2,71,65535);
            put(0,153,Coolant+tint);
            degree(0,v.coolant,tint);
        }
        if(mask&Inlet) {
            fill(161,150,149,2,65535);
            put(161,153,Air);
            degree(160,v.intake,0);
        }
    }
};
struct Panel {
    View visible{},pending{};
    uint32_t epoch=0;
    bool known=false;
    unsigned ready=0;
    void invalidate() {ready=0; known=false;}
    static bool allowed(const Update& u) {
        return u.owner==Owner::Driving && !u.data.operatorPrompt;
    }
    unsigned prepare(const Update& u,uint32_t now,uint16_t* pixels) {
        if(ready || !allowed(u) || !pixels || u.epoch!=epoch) invalidate();
        if(!allowed(u) || !pixels) return 0;
        epoch=u.epoch;
        pending=u.view(now);
        ready=known?changed(visible,pending):unsigned(All);
        if(ready) Canvas{pixels}.paint(pending,ready);
        return ready;
    }
    // Recheck with the latest snapshot immediately before handing regions to
    // the single panel owner. Invalidate on failed or interrupted transfers.
    unsigned present(const Update& u,uint32_t now) {
        if(!allowed(u) || epoch!=u.epoch) {invalidate();return 0;}
        if(!ready) return 0;
        if(changed(pending,u.view(now))) {invalidate();return 0;}
        visible=pending;
        known=true;
        unsigned mask=ready;
        ready=0;
        return mask;
    }
};
} // namespace dash

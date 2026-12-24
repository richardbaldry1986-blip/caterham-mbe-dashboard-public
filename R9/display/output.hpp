#pragma once
#include "read_b.hpp"

namespace dash {
// Owned storage: the producer's text buffers and CAN counters may change
// immediately after publication. The LCD task never reads the reader globals.
struct Status {
    char title[40]{}, line[52]{};
    uint16_t heading=0, colour=0, rateTenths=0;
    bool slow=false;
    uint32_t rpm=0, peak=0, route=0, events=0, count[3]{}, fast[3]{};
    bool summary=false, historical=false;
    int tenths=0, mv=0;
};
// One coherent copy. The UI owns transitions, the reader only supplies pairs.
struct Page {
    Owner owner=Owner::Commissioning;
    uint32_t epoch=0, highWater=0, lastUs=0;
    int64_t armedUs=0;
    PairedB pair{};
    Status status{};
    drive::Signal gps{}; // Relative to armedUs, in ms. Independent of ECU freshness.
    Update screen(uint32_t t) const {
        auto u=pair.screen(owner,epoch,t);
        if(owner==Owner::Driving && t!=UINT32_MAX)u.data.gpsMph=gps;
        return u;
    }
    void acceptGps(uint32_t token,drive::Signal signal){
        if(owner==Owner::Driving && epoch==token)gps=signal;
    }

    void select(Owner next,int64_t origin) {
        ++epoch;
        owner=next;
        armedUs=origin;
        highWater=lastUs=0;
        pair={};
        status={};
        gps={};
    }
    void accept(PairedB value) {
        if(value.epoch!=epoch ||
           (owner!=Owner::Driving && owner!=Owner::Commissioning)) return;
        if(!value.count) { pair={}; return; }
        if(value.count<=highWater) return;
        highWater=value.count;
        if(value.replyUs<=lastUs) { pair={}; return; }
        lastUs=value.replyUs;
        pair=value;
    }
    uint32_t elapsed(int64_t now) const {
        return armedUs>=0 && now>=armedUs && now-armedUs<UINT32_MAX
            ? uint32_t(now-armedUs) : UINT32_MAX;
    }
    // The initial status layout may take long enough for a handover or
    // expiry. Check again immediately before drawing live gauge text.
    bool permits(const Page& prepared,int64_t now) const {
        if(epoch!=prepared.epoch || owner!=prepared.owner) return false;
        if(owner!=Owner::Commissioning) return true;
        const auto mv=pair.throttleMv(owner,epoch,elapsed(now));
        return (mv==drive::missing?0:pair.count)==prepared.pair.count;
    }
};

struct Output {
    Panel panel{};
    uint32_t statusEpoch=0,statusCount=0;
    bool statusKnown=false;
    // Each write consumes its source synchronously. Never retain a pointer
    // into the framebuffer after returning. Partial bands have a 320px stride.
    template<class IO> void draw(IO& io,uint16_t* pixels) {
        auto p=io.latest();
        auto t=p.elapsed(io.now());
        if(p.owner!=Owner::Driving) {
            panel.invalidate();
            const int mv=p.pair.throttleMv(p.owner,p.epoch,t);
            if(mv==drive::missing) p.pair={};
            if(statusKnown && p.epoch==statusEpoch && p.pair.count==statusCount) return;
            io.status(p,mv);
            statusKnown=true;
            statusEpoch=p.epoch;
            statusCount=p.pair.count;
            return;
        }
        statusKnown=false;
        if(!panel.prepare(p.screen(t),t/1000,pixels)) return;
        p=io.latest();
        t=p.elapsed(io.now());
        auto mask=panel.present(p.screen(t),t/1000);
        for(unsigned i=0;i<4;++i) {
            if(!(mask&(1u<<i))) continue;
            const auto b=boxes[i];
            for(int y=b.y;y<b.y+b.h;) {
                const auto current=io.latest();
                t=current.elapsed(io.now());
                const auto u=current.screen(t);
                if(!Panel::allowed(u) || current.epoch!=panel.epoch ||
                   changed(panel.visible,u.view(t/1000))) {
                    panel.invalidate();
                    return;
                }
                const int rows=b.w==int(W) && y+4<=b.y+b.h ? 4 : 1;
                if(!io.write(b.x,y,b.w,rows,pixels+y*W+b.x)) {
                    panel.invalidate();
                    return;
                }
                y+=rows;
            }
        }
    }
};
}

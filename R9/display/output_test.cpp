#include "output.hpp"
#undef NDEBUG
#include <cassert>
#include <cstring>
#include <initializer_list>
using namespace dash;
static uint16_t pixels[W*H],glass[W*H],reference[W*H];
struct Mock {
    Page p{};
    int64_t clock=5000000000LL;
    unsigned writes=0,total=0,interrupt=0;
    Owner next=Owner::Driving;
    bool fail=false,expire=false;
    int voltage=0,statusCalls=0;
    Page latest() {return p;}
    int64_t now() {return clock;}
    void status(const Page& state,int mv) {
        assert(state.owner==p.owner && (mv!=drive::missing || !state.pair.count));
        voltage=mv;
        ++statusCalls;
    }
    bool write(int x,int y,int w,int h,const uint16_t* src) {
        assert(x>=0 && y>=0 && x+w<=320 && y+h<=240 && w*h<=1280);
        assert(src==pixels+y*W+x && (w==320 || h==1));
        ++writes;
        if(fail) return false;
        memcpy(glass+y*W+x,src,w*h*sizeof(*src));
        total+=w*h;
        if(writes==interrupt) {
            if(expire) clock=p.armedUs+p.pair.replyUs+750000;
            else p.select(next,p.armedUs);
        }
        return true;
    }
    void start(Owner owner=Owner::Driving) {
        p.select(owner,clock-600000);
        p.accept({p.epoch,1,502768,166,381});
        writes=total=interrupt=0;
        fail=expire=false;
    }
    void compare() {
        auto t=p.elapsed(clock);
        Canvas{reference}.paint(p.screen(t).view(t/1000),All);
        assert(!memcmp(reference,glass,sizeof glass));
    }
};
int main() {
    Mock io;
    Output out;
    auto draw=[&]{out.draw(io,pixels);};
    io.start();
    draw();
    assert(io.total==W*H);
    io.compare();
    io.total=0;
    draw();
    assert(!io.total);
    io.p.acceptGps(io.p.epoch,{68,600,500,true});
    draw();io.compare();
    assert(io.total==320*98 && out.panel.visible.speed==68 && out.panel.visible.coolant==17);
    io.p.acceptGps(io.p.epoch-1,{120,600,500,true});
    assert(io.p.gps.value==68);
    io.clock+=500000;
    draw();io.compare();
    assert(out.panel.visible.speed==drive::missing && out.panel.visible.coolant==17);
    io.p.acceptGps(io.p.epoch,{0,1100,500,true});
    io.clock+=200000;
    draw();io.compare();
    assert(out.panel.visible.speed==0 && out.panel.visible.coolant==drive::missing);
    io.start();
    assert(!io.p.gps.valid);
    draw();io.total=0;
    auto old=io.p.pair;
    io.p.accept({io.p.epoch,2,590000,181,382});
    io.p.accept(old);
    draw();
    assert(io.total==161*90 && io.p.pair.count==2);
    io.compare();
    io.p.accept({io.p.epoch,0,0,0,0});
    io.p.accept(old);
    draw();
    assert(out.panel.visible.banner==drive::Lost);
    io.compare();
    for(auto o:{Owner::Prompt,Owner::Stop,Owner::Fault,Owner::Lockout,Owner::Splash,Owner::Driving}) {
        io.start();
        io.interrupt=3;
        io.next=o;
        draw();
        assert(io.writes==3 && !out.panel.known);
        io.p.accept(old);
        assert(!io.p.pair.count);
        draw();
        if(o==Owner::Driving) assert(io.total==W*H+3*1280);
        else assert(io.writes==3);
    }
    io.start();
    io.interrupt=40;
    io.expire=true;
    draw();
    assert(io.writes==40 && !out.panel.known);
    draw();
    assert(out.panel.visible.banner==drive::Lost);
    io.compare();
    io.start();
    io.fail=true;
    draw();
    assert(!out.panel.known && !io.total);
    io.fail=false;
    draw();
    assert(io.total==W*H);
    io.compare();
    io.start(Owner::Commissioning);
    draw();
    assert(io.voltage==381);
    const auto calls=io.statusCalls;
    draw();
    assert(io.statusCalls==calls);
    io.clock+=750000;
    draw();
    assert(io.voltage==drive::missing && !io.writes && io.statusCalls==calls+1);
    io.p.select(Owner::Fault,0);
    draw();
    assert(io.statusCalls==calls+2);
}

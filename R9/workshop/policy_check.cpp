#include "radio_policy.hpp"
#include "station_input.hpp"
#include <cassert>
#include <cstdio>
using namespace seven;
static void checkInput(){
    StationInput in{};
    for(unsigned name=1;name<=32;++name)for(unsigned pw=8;pw<=63;++pw){
        assert(in.feed(0xa4)==StationInput::More);
        assert(in.feed(name)==StationInput::More);
        assert(in.feed(pw)==StationInput::More);
        for(unsigned i=0;i<name+pw;++i)
            assert(in.feed(i<name?0xc3:'x')==(i+1==name+pw?StationInput::Ready:StationInput::More));
        assert(in.n==3+name+pw);
        in.clear();
        for(auto b:in.data)assert(!b);
    }
    assert(in.feed('M')==StationInput::Invalid);
    in.feed(0xa4);assert(in.feed(33)==StationInput::Invalid);
    in.feed(0xa4);in.feed(32);assert(in.feed(64)==StationInput::Invalid);
    in.feed(0xa4);in.feed(1);in.feed(8);in.feed('x');
    assert(in.feed(10)==StationInput::Invalid);
    for(auto b:in.data)assert(!b);
    puts("PASS 1792 input length pairs, invalid messages and clearing");
}
int main(){
    checkInput();
    assert(miniName("RaceBox Mini S 0123456789"));
    assert(!miniName("RaceBox Mini 0123456789") && !miniName("RaceBox Mini S 123456789X"));
    assert(!miniName("RaceBox Mini S 01234567890") && !miniName(""));
    Permit ok{true,true,true,true};
    for(unsigned mask=0;mask<15;mask++){
        Permit missing{bool(mask&1),bool(mask&2),bool(mask&4),bool(mask&8)};
        Radio a{};
        assert(!a.select(true,1,missing)&&!a.select(false,1,missing));
        assert(a.select(true,10,ok));
        a.tick(11,ok,true);assert(a.mode==Mode::Online);
        a.tick(12,missing,true);assert(a.mode==Mode::Stopping);
        a.stopped(false);assert(!a.select(false,13,ok));
        a.stopped(true);assert(a.select(false,14,ok));
        assert(!a.select(true,15,ok));
        a.tick(16,missing,false);assert(a.mode==Mode::Stopping);
    }
    const uint32_t base=UINT32_MAX-300;
    Radio b{};
    assert(b.select(true,base,ok));
    b.tick(base+14999,ok,false);assert(b.mode==Mode::Joining);
    b.tick(base+15000,ok,true);assert(b.mode==Mode::Stopping);
    b.stopped(true);assert(b.select(true,base,ok));
    b.tick(base+100,ok,true);assert(!b.select(false,base+101,ok));
    b.tick(base+119999,ok,true);assert(b.mode==Mode::Online);
    b.tick(base+120000,ok,true);assert(b.mode==Mode::Stopping);
    b.stopped(true);assert(b.select(true,base,ok));
    b.tick(base+1,ok,true);b.tick(base+2,ok,false);assert(b.mode==Mode::Stopping);
    b.tick(base+3,ok,true);assert(b.mode==Mode::Stopping);
    puts("PASS local selection, isolation loss, exclusive modes, timeouts, network loss, shutdown acknowledgement and rollover");
}
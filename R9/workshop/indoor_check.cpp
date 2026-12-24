#include <cassert>
#include <cstring>
#include <cstdio>
#include "motion.hpp"
#include "mini_stream.hpp"
#include "indoor.hpp"
#include "mini_drive.hpp"
#include "mini_rx.hpp"
using namespace seven;
static MiniStream s{};
static Rate rate{};
void packet(unsigned at,unsigned stamp,bool fix,bool corrupt=false,unsigned speed=0){
    uint8_t bytes[88]={181,98,255,1,80,0};
    for(unsigned i=0;i<4;++i){
        bytes[i+6]=stamp>>(8*i);bytes[i+54]=speed>>(8*i);
    }
    bytes[26]=fix?3:0;bytes[27]=fix;bytes[29]=fix?12:0;
    bytes[73]=92;
    for(unsigned i=2;i<86;++i){bytes[86]+=bytes[i];bytes[87]+=bytes[86];}
    if(corrupt)bytes[87]^=4;
    for(auto b:bytes)s.feed(b,at);
}
struct Block {unsigned om_len; const uint8_t *om_data; Block* next;};
static void testChains(){
    auto next=[](Block* b){return b->next;};
    uint8_t out[512];
    MiniStream stock{},full{};
    stock.link(true);full.link(true);
    RxStats stats{};
    // Counterexample only. 25 selected splits, not captured notifications.
    for(unsigned i=0;i<322;++i){
        const auto at=40*i;
        packet(at,at+4000,false);
        const auto* frame=s.wire.buf;
        const unsigned cut=(i%13==0)?20:88;
        Block tail{88-cut,frame+cut,nullptr},head{cut,frame,cut<88?&tail:nullptr};
        for(unsigned j=0;j<cut;++j)stock.feed(frame[j],at);
        unsigned n=collectMini(&head,next,out);
        stats.record(n,cut,false);
        assert(n==88 && !memcmp(frame,out,n));
        for(unsigned j=0;j<n;++j)full.feed(out[j],at);
    }
    assert(stock.packets==297 && stock.checksums==25 && !stock.expired);
    assert(stats.chains==25 && stats.bytes==322*88 && !stats.shorter);
    assert(full.packets==322 && full.bad==0 && !full.accepted);
    for(unsigned cut=1;cut<88;++cut){
        auto p=s.wire.buf;
        Block tail{88-cut,p+cut,nullptr},empty{0,nullptr,&tail},head{cut,p,&empty};
        assert(collectMini(&head,next,out)==88 && !memcmp(p,out,88));
    }
    Block invalid{513,nullptr,nullptr};
    assert(!collectMini(&invalid,next,out));
    full.feed(181,13000);full.feed(98,13500);
    assert(full.expired==1 && full.bad==1 && !full.checksums);
    puts("Synthetic 25 truncated notifications: stock 297/322, complete 322/322. All 87 splits, oversize and expiry passed.");
}
static void compareBand(){
    static uint16_t pixels[pixelCount+2],whole[dash::W*dash::H];
    pixels[0]=pixels[pixelCount+1]=0xcafe;
    dash::Canvas{whole}.paint(drive::select(drive::Snapshot{},0),dash::All);
    paintUnconnectedEngine(pixels+1);
    assert(!memcmp(pixels+1,whole+150*320,320*90*2));
    for(int mph=0;mph<=301;++mph){
        drive::View v{};
        v.speed=mph==301?drive::missing:mph;
        dash::Canvas{whole}.paint(v,dash::All);
        paintSpeed(pixels+1,v.speed);
        assert(!memcmp(pixels+1,whole+band.y*dash::W,2*pixelCount));
        assert(pixels[0]==0xcafe && pixels[pixelCount+1]==0xcafe);
    }
}
int main(){
    compareBand();
    s.link(true);testChains();s={};
    auto display=[](unsigned t){return view(Stage::Subscribed,t,s,rate);};
    assert(!strcmp(view(Stage::Ready,0,s,rate).state,"READY"));
    s.link(true);
    assert(display(0).battery==-1);
    for(unsigned i=0;i<287;++i){
        auto t=100+i*40;packet(t,4000+i*40,false);
        auto v=display(t);
        assert(v.battery==92 && v.sats==0 && v.mph10==-1 && !strcmp(v.state,"NO GPS FIX"));
        if(i>=25)assert(v.hz10==250);
    }
    assert(s.links==1 && !s.fixLinks && dashboardSpeed(Stage::Subscribed,s,11540)==drive::missing);
    assert(s.packets==287 && !s.accepted && !s.bad);
    packet(11580,15480,true);
    assert(display(11580).mph10==0);
    assert(s.fixLinks==1 && dashboardSpeed(Stage::Subscribed,s,11580)==0);
    packet(11620,15520,true,false,44704);
    assert(display(11620).mph10==1000);
    assert(dashboardSpeed(Stage::Subscribed,s,11620)==100);
    assert(dashboardSpeed(Stage::Retry,s,11620)==drive::missing);
    assert(dashboardSpeed(Stage::Stopping,s,11620)==drive::missing);
    dash::Page page{};
    page.select(dash::Owner::Driving,0);
    page.accept({page.epoch,1,10000,920,380});
    page.acceptGps(page.epoch,gpsSignal(Stage::Subscribed,s,11720,20));
    assert(page.screen(419999).view(419).speed==100);
    assert(page.screen(420000).view(420).speed==drive::missing);
    assert(page.screen(420000).view(420).coolant==92);
    packet(11660,15520,true);
    assert(display(12119).mph10==1000 && display(12120).mph10==-1);
    assert(display(12160).battery==-1 && display(12160).hz10==-1);
    packet(12200,16100,true);
    assert(display(12200).mph10==0);
    packet(12240,16140,true,true);
    assert(display(12240).mph10==-1 && s.bad==1 && s.checksums==1 && !s.expired);
    packet(12280,16180,true);
    assert(display(12280).mph10==0);
    assert(view(Stage::Stopping,12280,s,rate).mph10==-1);
    s.link(false);assert(display(12281).battery==-1);
    s.link(true);packet(12320,16180,true);
    assert(display(12320).mph10==-1);
    assert(s.links==2 && s.fixLinks==1 && dashboardSpeed(Stage::Subscribed,s,12320)==drive::missing);
    packet(12360,16220,true);assert(display(12360).mph10==0);
    assert(s.fixLinks==2 && dashboardSpeed(Stage::Subscribed,s,12360)==0);
    puts("PASS dashboard pixels 0..300 and NO GPS, age across clocks, link and fresh fix counters");
    puts("PASS simulated 287 indoor packets at 25 Hz, 92% battery, no false zero, 3D speed, expiry, bad checksum, stop and reconnect");
}
// Pipe a paired capture to stdin, or run with the embedded single-pair fixture.
#undef NDEBUG
#include "M5GFX.h"
#include "../../../R8r/firmware/Caterham_C5_r8r/timing.hpp"
#include "../../../R8r/firmware/Caterham_C5_r8r/panel.hpp"
#include "../../../R8r/firmware/Caterham_C5_r8r/pacing.hpp"
#include "../../../R8r/firmware/Caterham_C5_r8r/session.hpp"
#include "../../../R8r/firmware/Caterham_C5_r8r/meter.hpp"
#include "../output.hpp"
#include "../commission.hpp"
using namespace dash;
static uint16_t pixels[W*H];
static constexpr int64_t arm=78026502;
struct Entry {uint32_t sent[2],done[2],rx;};
struct Sink {
    Page p{};
    int64_t clock=arm;
    Output out{};
    commission::Painter painter{};
    unsigned writes=0;
    uint32_t select(Owner o,int64_t origin,const Status& status,PairedB b={}) {
        p.select(o,origin);
        b.epoch=p.epoch;
        submit(b,status);
        return p.epoch;
    }
    void submit(PairedB b,const Status& status) {p.status=status;p.accept(b);}
    Page latest(){return p;}
    int64_t now(){return clock;}
    void status(const Page& page,int mv){
        painter.draw(page,mv,[this](const Page& pending){return p.permits(pending,clock);});
    }
    bool write(int,int,int,int,const uint16_t*){++writes;return true;}
    void draw(){out.draw(*this,pixels);}
};
static bool at(int y,const char* s,int col=0){return !strcmp(screen.field[y][col],s);}
#ifdef R9_LIVE_TEST
#include "../live_fields.hpp"
#include "../replay.hpp"
int main() {
    assert(::panel() && drawArtwork());
    Sink sink;
    commission::Source<Sink> ui{sink};
    commission::LiveFields extra;
    ui.title("r10 LISTEN ONLY",mint);
    const unsigned initial=screen.clears;
    for(unsigned i=0;i<312;++i) {
        const char* message=i%2?"ACK READY / NO READ":"OBSERVING / NO READ";
        ui.prompt(message,i%2?mint:muted);
        sink.draw();
        assert(at(213,message) && screen.clears==initial+1);
    }
    ui.prompt("UNSEEN",muted);
    ui.prompt("OBSERVING / NO READ",muted);
    sink.draw();
    assert(screen.clears==initial+2);
    ui.title("R10 ACK ONLY",amber);
    ui.prompt("OBSERVE / NO REQUEST",amber);
    sink.draw();
    assert(screen.clears==initial+3 && at(8,"R10 ACK ONLY"));
    Session s{};
    adaptive::Meter meter{};
    adaptiveIdle=true;
    r7_step(&s,Arm,0,adaptive::limit,nullptr);
    ui.title("10 HZ IDLE",amber);
    ui.prompt("WAITING FOR COOLANT",muted);
    unsigned n=0,gap=0;
    auto draw=[&](bool repaint=false) {
        sink.draw();
        extra.draw(sink.p,sink.out.panel,sink.p.elapsed(sink.clock),repaint);
    };
    for(const auto& e:replay::rows) {
        if(gap<replay::pauseCount && replay::pauses[gap].after==n) {
            meter={};
            sink.clock=arm+replay::pauses[gap++].at;
            ui.prompt("CHECKING CAN / PAUSED",amber);
            draw();
            assert(at(213,"CHECKING CAN / PAUSED") && at(23,"",1));
        }
        const auto token=ui.token;
        r7_step(&s,Tick,e.sent[0],0,nullptr);
        r7_step(&s,Sent,e.done[0],0,nullptr);
        r7_step(&s,Sent,e.done[1],1,nullptr);
        r7_step(&s,Reply,e.rx,response,e.bytes);
        meter.add(e.rx,10,10);
        sink.clock=arm+e.rx;
        ++n;
        ui.logged(token,s,e,n,2*n,arm,meter,10,true);
        draw();
        const unsigned rate=meter.tenths(e.rx);
        assert(sink.p.status.rateTenths==rate);
        assert(s.valid==n && sink.p.pair.count==n && at(23,"0.38 V",1));
        if(rate) {
            char actual[16];
            snprintf(actual,sizeof actual,"%2u.%u Hz",rate/10,rate%10);
            assert(at(131,actual,1));
        } else assert(!strstr(screen.field[131][1],"Hz"));
        assert(sink.out.panel.visible.coolant==(s.tenths+5)/10);
    }
    assert(n==1036 && gap==2);
    screen.field[23][1][0]=0;
    draw(true);
    assert(at(23,"0.38 V",1));
    const auto prints=screen.voltageWrites;
    for(auto mv : {376,381,384,375}) {
        sink.p.pair.mv=mv;
        ++sink.p.pair.count;
        draw();
        assert(at(23,"0.38 V",1) && screen.voltageWrites==prints);
    }
    sink.p.pair.mv=385;
    ++sink.p.pair.count;
    draw();
    assert(at(23,"0.39 V",1) && screen.voltageWrites==prints+1);
    // Exercise a changed voltage without converting it to percent.
    sink.p.status.rateTenths=49;
    sink.p.status.slow=false;
    sink.p.pair.mv=4250;
    ++sink.p.pair.count;
    draw();
    assert(at(23,"4.25 V",1) && at(131," 4.9 Hz",1));
    sink.p.status.rateTenths=0;
    ++sink.p.pair.count;
    draw();
    assert(at(131,"       ",1));
    sink.clock+=750000;
    draw(true);
    assert(sink.out.panel.visible.banner==drive::Lost && !strstr(screen.field[131][1],"Hz"));
    ui.stop("TX STOP");
    draw();
    assert(at(8,"TX STOP") && at(23,"",1) && at(168,"   --",1));
    puts("PASS 1036 paired samples, two pauses, voltage, Hz, repaint, stale and stop");
}
#elif defined(R9_USB_TEST)
#include "../replay.hpp"
int main() {
    assert(::panel() && drawArtwork() && screen.splash);
    Sink sink;
    replay::Player<Sink> player(sink);
    player.tick(arm,true);
    assert(!player.index && player.phase==replay::Ready);
    player.play(arm);
    unsigned gaugesShown=0,drivingShown=0,pausesSeen=0;
    for(unsigned t=0;t<=replay::endUs+1000;t+=1000) {
        sink.clock=arm+t;
        const unsigned before=player.index,gap=player.gap;
        // One false CDC sample at the observed stop and one longer outage
        // covering the return to commissioning. Never issue another PLAY.
        const bool connected=t!=78278000 && !(t>=79900000 && t<81500000);
        player.tick(sink.clock,connected);
        sink.draw();
        if(player.gap!=gap) {
            assert(at(213,"REPLAY / CAN PAUSED") && at(67,"   --") && !sink.p.pair.count);
            ++pausesSeen;
        }
        if(before==player.index) continue;
        const auto& row=replay::rows[before];
        assert(sink.p.pair.replyUs==row.rx && sink.p.pair.count==before+1);
        if(row.rx>=20000000 && row.rx<80000000) {
            assert(sink.p.owner==Owner::Driving && sink.out.panel.known);
            assert(sink.out.panel.visible.coolant==(player.session.tenths+5)/10);
            ++drivingShown;
        } else {
            assert(at(8,"R9 USB REPLAY") && at(168,"0.381",1));
            ++gaugesShown;
        }
    }
    assert(player.phase==replay::Finished && player.index==1036 && pausesSeen==2);
    assert(player.usbGaps==2 && !player.usbDown && player.origin==arm);
    assert(!sink.p.pair.count && at(8,"REPLAY END") && at(67,"   --") && at(168,"   --",1));
    player.play(sink.clock);
    assert(player.phase==replay::Finished);
    assert(drawArtwork() && screen.splash);
    Sink early;
    replay::Player<Sink> cancelled(early);
    cancelled.stop("REPLAY STOPPED");
    cancelled.play(arm);
    cancelled.tick(arm+1000000,true);
    early.draw();
    assert(!cancelled.index && at(8,"REPLAY STOPPED") && !screen.splash);
    printf("PASS commissioning=%u driving=%u pauses=%u end, cancel, no restart\n",
           gaugesShown,drivingShown,pausesSeen);
}
#else
int main(int argc,char**) {
    assert(::panel() && drawArtwork() && screen.splash);
    checkingPower();
    assert(!screen.splash && at(147,"THROTTLE V",1));
    Sink sink;
    commission::Source<Sink> ui{sink};
    ui.title("R9 LISTEN ONLY",mint);
    ui.prompt("ACK READY / NO READ",mint);
    sink.draw();
    assert(at(8,"R9 LISTEN ONLY") && at(213,"ACK READY / NO READ") && at(168,"   --",1));
    ui.title("R10 ACK ONLY",amber);
    ui.prompt("B READY / NO REQUEST",amber);
    sink.draw();
    assert(at(213,"B READY / NO REQUEST"));
    ui.title("10 HZ IDLE",amber);
    ui.prompt("WAITING FOR COOLANT",muted);
    Session s{};
    adaptive::Meter meter{};
    adaptiveIdle=true;
    r7_step(&s,Arm,0,adaptive::limit,nullptr);
    Entry e{};
    unsigned n=0;
    char row[256]="1,500647,501023,501486,501780,502768,0781934A80136E05";
    while(argc==1 ? !n : bool(fgets(row,sizeof row,stdin))) {
        Entry sample{};
        unsigned k;
        char hex[17]{};
        if(sscanf(row,"%u,%u,%u,%u,%u,%u,%16[0-9a-fA-F]",&k,&sample.sent[0],&sample.done[0],
                  &sample.sent[1],&sample.done[1],&sample.rx,hex)!=7) continue;
        e=sample;
        assert(k==++n && strlen(hex)==16);
        uint8_t bytes[8]{};
        for(int j=0;j<8;j++) assert(sscanf(hex+2*j,"%2hhx",&bytes[j])==1);
        const auto token=ui.token;
        r7_step(&s,Tick,e.sent[0],0,nullptr);
        r7_step(&s,Sent,e.done[0],0,nullptr);
        r7_step(&s,Sent,e.done[1],1,nullptr);
        r7_step(&s,Reply,e.rx,response,bytes);
        assert(s.valid==n && s.phase==Gap);
        meter.add(e.rx,10,10);
        sink.clock=arm+e.rx;
        ui.logged(token,s,e,n,2*n,arm,meter,10);
        sink.draw();
        char rpm[16],temp[16],count[20];
        snprintf(rpm,sizeof rpm,"%5u",s.rpm);
        snprintf(temp,sizeof temp,"%5.1f",s.tenths/10.);
        snprintf(count,sizeof count,"#%u",n);
        assert(at(168,rpm) && at(67,temp) && at(168,"0.381",1));
        assert(strstr(screen.field[213][0],count) && sink.p.pair.replyUs==e.rx);
    }
    assert(n==(argc==1?1u:35u));
    printf("%u paired readings, last %s C %s V %s rpm | %s\n",n,screen.field[67][0],
           screen.field[168][1],screen.field[168][0],screen.field[213][0]);
    auto prepared=sink.p;
    sink.clock+=749999;
    assert(sink.p.permits(prepared,sink.clock));
    sink.draw();
    assert(at(168,"0.381",1));
    ++sink.clock;
    assert(!sink.p.permits(prepared,sink.clock));
    sink.draw();
    assert(at(168,"   --",1) && at(67,"   --") && at(213,"DATA NOT LIVE"));
    const auto old=ui.token;
    ui.prompt("CHECKING CAN / PAUSED",amber);
    assert(!sink.p.permits(prepared,arm+e.rx));
    ui.logged(old,s,e,n,2*n,arm,meter,10);
    sink.draw();
    assert(at(213,"CHECKING CAN / PAUSED"));
    // Separate synthetic handovers with a fresh display clock.
    sink.clock=arm+e.rx;
    ui.logged(ui.token,s,e,n,2*n-1,arm,meter,10);
    sink.draw();
    assert(!sink.p.pair.count && at(213,"DATA NOT LIVE"));
    ui.logged(ui.token,s,e,n-1,2*n,arm,meter,10);
    sink.draw();
    assert(!sink.p.pair.count);
    ui.logged(ui.token,s,e,n,2*n,arm,meter,10,true);
    sink.draw();
    assert(sink.writes && sink.out.panel.visible.coolant==17);
    const auto pending=ui.token;
    ui.stop("TX STOP");
    ui.logged(pending,s,e,n,2*n,arm,meter,10);
    sink.draw();
    assert(at(8,"TX STOP") && at(67,"   --") && at(213,"STOP / NOT LIVE"));
    Cadence rows[3]{};
    rows[2].count=99;
    ui.finish(false,"TX STOP","35/36 STOPPED",s,rows,0,2);
    rows[2].count=0;
    sink.draw();
    assert(strstr(screen.field[139][0],"99") && at(168,"",1) && at(213,"35/36 STOPPED"));
    ui.finish(true,"COMPLETE","LISTEN ONLY",s,rows,0,0);
    sink.draw();
    assert(at(8,"LAST / NOT LIVE") && at(168,"0.381",1) && !sink.p.pair.count);
    puts("PASS status, expiry, priority, rejection, driving, fault and historical summary");
}
#endif

#pragma once
#include <algorithm>
#include <vector>
namespace tests {
using namespace study;
struct Times {
    unsigned first=0,last=0,count=0;
    std::vector<unsigned> gaps;
    void record(unsigned now) {
        if(!count) first=now;
        else { CHECK(now>last); gaps.push_back(now-last); }
        last=now;
        ++count;
    }
    double rate() const {return count<2?0.:1000000.*(count-1)/(last-first);}
    unsigned p95() {
        std::sort(gaps.begin(),gaps.end());
        return gaps.empty()?0:gaps[(gaps.size()*95-1)/100];
    }
    unsigned worst() const {
        return gaps.empty()?0:*std::max_element(gaps.begin(),gaps.end());
    }
};
enum class Load { Ideal, Timer, Loop, Prepared, Overrun, Edge, Blocked, Burst, Pressure, Timeout, Delayed };
inline void measure(const char* label,Load load,unsigned seed) {
    Refresh plan;
    CHECK(plan.begin(0xfffff000u));
    Times start,fast,slow,requests;
    unsigned throttle=0,minGuard=50000,lastRx=0;
    const auto random=[&seed]() {
        seed=seed*1664525u+1013904223u;
        return seed;
    };
    const bool fixed=load==Load::Ideal;
    for(unsigned i=0;plan.fastDue<=Refresh::duration-Refresh::timeout;++i) {
        const bool work=load==Load::Loop || load==Load::Prepared || load==Load::Overrun;
        unsigned lag=work?random()%(load==Load::Overrun?1500:1000):0;
        if(load==Load::Pressure && (i==30 || i==50)) lag=8000;
        unsigned t=load==Load::Prepared || load==Load::Overrun?
            plan.preparedStart(lag):plan.fastDue+lag;
        if(t>Refresh::duration-Refresh::timeout) break;
        if(!plan.fast(t)) break;
        if(i) {
            CHECK(t-start.last>=50000 && t>=lastRx+Refresh::guard);
            minGuard=std::min(minGuard,t-lastRx);
        }
        start.record(t);
        unsigned cost=fixed?1904:1500+random()%2001;
        if(load==Load::Edge) cost=8000;
        if(load==Load::Blocked) cost=8001;
        if(load==Load::Burst && t>=1450000 && t<3200000) cost=11000;
        auto reply=b;
        const unsigned rpm=850+i%920;
        reply.bytes[6]=uint8_t(rpm);
        reply.bytes[7]=uint8_t(rpm>>8);
        const unsigned raw=5000+(i%400)*125;
        reply.bytes[4]=uint8_t(raw);
        reply.bytes[5]=uint8_t(raw>>8);
        unsigned rx=t+cost;
        CHECK(plan.reply(reply,rx));
        lastRx=rx;
        fast.record(rx);
        auto& bus=plan.bus;
        const unsigned ms=rx/1000;
        CHECK(bus.rpm.fresh(ms) && bus.rpm.value==int(rpm));
        CHECK(bus.preview.estimate.at==ms && bus.mv==millivolts(raw));
        CHECK(bus.preview.estimate.value==span(bus.mv));
        CHECK(bus.preview.estimate.valid);
        ++throttle;
        if(load==Load::Burst && i==45) {
            auto view=bus.preview.select(bus.data,ms);
            CHECK(view.intake==missing && view.battery==missing && view.throttle!=missing);
        }
        unsigned slot=plan.candidate();
        if(load==Load::Delayed && i==10) slot+=3000;
        if(slot>=plan.fastDue || slot>=Refresh::duration) continue;
        if(plan.consider(slot)!=Group::AirSupply) {
            CHECK(bus.enabled && bus.waiting==Group::None);
            continue;
        }
        CHECK(slot>=rx+Refresh::guard && slot+Refresh::timeout+Refresh::guard<=plan.fastDue);
        minGuard=std::min(minGuard,slot-rx);
        if(requests.count) CHECK(slot-requests.last>=1000000);
        requests.record(slot);
        const unsigned delay=load==Load::Edge?39999:fixed?2000:1500+random()%2001;
        if(load==Load::Timeout) {
            CHECK(!plan.sync(slot+40000));
            break;
        }
        CHECK(plan.reply(pair,slot+delay));
        lastRx=slot+delay;
        slow.record(lastRx);
        CHECK(bus.rpm.at==ms && bus.preview.estimate.at==ms);
        CHECK(bus.preview.air.at==lastRx/1000 && bus.data.batteryMv.at==lastRx/1000);
    }
    CHECK(throttle==fast.count && fast.count==plan.bus.fastCount && slow.count==plan.bus.slowCount);
    if(load==Load::Pressure || load==Load::Timeout) {
        CHECK(!plan.bus.enabled && !plan.bus.rpm.valid && !plan.bus.preview.estimate.valid);
        CHECK(!plan.fast(plan.fastDue));
        CHECK(fast.count==(load==Load::Pressure?50u:11u));
        return;
    }
    CHECK(plan.bus.enabled && plan.bus.waiting==Group::None);
    CHECK(fast.p95()<=60000 && fast.worst()<100000);
    if(load==Load::Loop || load==Load::Overrun) CHECK(fast.rate()>19.7 && fast.rate()<20);
    else CHECK(fast.count==18000 && start.rate()==20.0);
    if(load==Load::Blocked) CHECK(!slow.count && plan.deferred);
    if(load==Load::Burst) CHECK(slow.worst()>1500000 && plan.deferred);
    if(load==Load::Delayed) CHECK(requests.first>=552500 && requests.first<=554500);
    if(fixed || load==Load::Timer || load==Load::Edge || load==Load::Prepared)
        CHECK(slow.count==900 && requests.rate()==1. && slow.worst()<1010000);
    std::printf("%-10s fast=%u %.6f Hz gaps_us=%u/%u slow=%u %.6f Hz worst_us=%u deferred=%u guard_us=%u\n",
        label,fast.count,fast.rate(),fast.p95(),fast.worst(),slow.count,slow.rate(),slow.worst(),plan.deferred,minGuard);
}

inline void refreshTests() {
    measure("ideal",Load::Ideal,992);
    measure("timer",Load::Timer,992);
    measure("timer2",Load::Timer,94);
    measure("loop",Load::Loop,992);
    measure("prepared",Load::Prepared,992);
    measure("overrun",Load::Overrun,992);
    measure("edge",Load::Edge,992);
    measure("blocked",Load::Blocked,992);
    measure("burst",Load::Burst,992);
    measure("delayed",Load::Delayed,992);
    measure("pressure",Load::Pressure,992);
    measure("timeout",Load::Timeout,992);
    Refresh cancel;
    CHECK(cancel.begin(0) && cancel.fast(0) && cancel.reply(b,1904));
    CHECK(!cancel.stop(Error::Cancelled) && !cancel.fast(50000));
    Refresh late;
    CHECK(late.begin(0) && late.fast(0) && late.reply(b,1800));
    CHECK(!late.fast(49999) && !late.bus.enabled);
    Refresh wrong;
    CHECK(wrong.begin(0) && wrong.fast(0) && !wrong.reply(pair,1904));
    CHECK(!wrong.bus.enabled);
    DisplayClock clock{};
    drive::View v{0,80,20,42,13800,drive::Brand,false};
    const unsigned wrap=0xfffff000u;
    for(unsigned i=0;i<18000;++i) {
        const unsigned now=wrap+i*50;
        v.coolant=80+int(i%11);
        v.speed=int(i%155);
        clock.observe(v,now,1,true);
        auto shown=clock.apply(v,now,1);
        CHECK(shown.coolant==80+int((i/20*20)%11));
        CHECK(shown.speed==int((i/2*2)%155));
    }
    CHECK(clock.coolant.updates==900 && clock.speed.updates==9000);
    clock.observe(v,wrap+899951,1,false);
    CHECK(clock.coolant.value==missing && clock.speed.value==missing);
    std::puts("PASS two 900 s timer runs, stop paths and display clock wrap");
}
} // namespace tests

#pragma once
#include "acquisition.hpp"

namespace study {
// Offline steady-state scheduler, in elapsed us. The caller supplies times,
// not commands. The active replay is bounded to 900 s from its own epoch.
struct Refresh {
    static constexpr uint32_t fastPeriod=50000, slowPeriod=1000000;
    static constexpr uint32_t timeout=40000, guard=1000, duration=900000000;
    TimedReplay<1000> bus{};
    uint32_t fastDue=0,slowDue=508000,lastFast=0,earliest=0,freeAt=0;
    unsigned deferred=0,pressure=0;
    bool opportunity=false;
    bool begin(uint32_t epoch) {return bus.begin(epoch);}
    bool stop(Error why=Error::Order) {return bus.stop(why);}
    bool sync(uint32_t t) {
        return t<duration?bus.tick(bus.opened+t):stop(Error::Deadline);
    }
    // Prepare locally in the guard interval. With no preceding exchange,
    // the first trigger is the origin. Excess preparation time delays B.
    uint32_t preparedStart(uint32_t work) const {
        if(!fastDue) return 0;
        uint32_t wake=fastDue-guard;
        uint32_t ready=(wake>freeAt?wake:freeAt)+work;
        return ready>fastDue?ready:fastDue;
    }
    bool fast(uint32_t t) {
        if(!sync(t)) return false;
        if(t<fastDue || t>duration-timeout) return stop();
        if(t-fastDue>=5000) ++pressure;
        if(pressure>=2) return stop(Error::Deadline);
        if(!bus.expect(Group::Fast,bus.opened+t)) return false;
        lastFast=t;
        fastDue=t+fastPeriod; // no shorter interval after a late start
        opportunity=false;
        return true;
    }
    // Earliest eligible instant in the current gap. Do not wait past
    // fastDue for a slow slot. The event loop always wakes for B first.
    uint32_t candidate() const {return earliest>slowDue?earliest:slowDue;}
    bool reply(const Reply& r,uint32_t t) {
        if(!sync(t)) return false;
        bool fastReply=bus.waiting==Group::Fast;
        if(!bus.receive(r,bus.opened+t)) return false;
        freeAt=t;
        if(fastReply) {
            if(t-lastFast>=25000 && ++pressure>=2) return stop(Error::Deadline);
            if(bus.fastCount%200==0) pressure=0;
            earliest=t+guard;
            opportunity=true;
        }
        return true;
    }
    // Open at most one slow window after each accepted B. Recheck at the
    // actual proposed start, so a delayed handoff cannot consume fast time.
    Group consider(uint32_t t) {
        if(!sync(t)) return Group::None;
        if(!opportunity || bus.waiting!=Group::None || t<slowDue || t<earliest)
            return Group::None;
        opportunity=false;
        if(t+timeout+guard>fastDue || t+timeout>=duration) {
            ++deferred;
            return Group::None;
        }
        if(!bus.expect(Group::AirSupply,bus.opened+t)) return Group::None;
        slowDue=t+slowPeriod;
        return Group::AirSupply;
    }
};

// Consumer-only sample and hold. Validate the latest view first. A held
// value must never renew a sensor timestamp or suppress a fault/expiry.
struct Hold {
    uint32_t since=0;
    int value=missing;
    unsigned updates=0;
    int take(int next,uint32_t now,uint32_t period,bool force=false) {
        if(next==missing) {value=missing;return missing;}
        if(force || value==missing || now-since>=period) {
            value=next; since=now; ++updates;
        }
        return value;
    }
};
struct DisplayClock {
    Hold coolant{},speed{};
    drive::Header previous=drive::Lost;
    uint32_t epoch=0;
    void observe(const drive::View& v,uint32_t now,uint32_t session,bool driving) {
        if(!driving || v.yieldScreen || session!=epoch) {
            *this={}; epoch=session;
            if(!driving || v.yieldScreen) return;
        }
        coolant.take(v.coolant,now,1000,previous!=v.banner || v.banner!=drive::Brand);
        speed.take(v.speed,now,100);
        previous=v.banner;
    }
    drive::View apply(drive::View v,uint32_t now,uint32_t session) const {
        if(epoch!=session || v.yieldScreen) return v;
        if(v.banner==drive::Brand && v.coolant!=missing && coolant.value!=missing && previous==v.banner &&
           now-coolant.since<1000) v.coolant=coolant.value;
        if(v.speed!=missing && speed.value!=missing && now-speed.since<100) v.speed=speed.value;
        return v;
    }
};
} // namespace study

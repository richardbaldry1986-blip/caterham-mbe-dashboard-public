#pragma once
#include "../../R8a/display/view.hpp"

// Offline R9 only. There is no transmitter, CAN driver, diagnostic request
// constructor or approval state. A simulated slot is just an expected reply.
namespace study {
using drive::missing;
constexpr unsigned fastLife=500, airLife=1500;
constexpr int closedMv=380, openMv=4450;
constexpr int lowMv=366, highMv=4468; // outer limits observed in the two histories
inline int millivolts(unsigned word) {
    return word<=65535 ? int((word*5000u+32767u)/65535u) : missing;
}
inline int span(int mv) {
    if(mv<lowMv || mv>highMv) return missing;
    if(mv<=closedMv) return 0;
    if(mv>=openMv) return 100;
    return ((mv-closedMv)*100+(openMv-closedMv)/2)/(openMv-closedMv);
}
inline int temperature(unsigned word) {
    // Round the decoded word directly to the display unit, without first
    // rounding to tenths. No code is assumed to be a sensor error sentinel.
    return word<=65535 ? int((word*160u+32767u)/65535u)-30 : missing;
}

struct Preview {
    drive::Signal estimate{},air{};
    // Overlays belong only to the labelled study. Never change the production
    // calibrated or verified flags. Re-evaluate freshness at handoff too.
    drive::View select(const drive::Snapshot& s,uint32_t now) const {
        auto v=drive::select(s,now);
        if(v.banner==drive::Lost || v.yieldScreen) return v;
        if(v.banner==drive::Brand && !s.throttleCalibrated)
            v.throttle=drive::checked(estimate,now,0,100);
        if(!s.intakeVerified) v.intake=drive::checked(air,now,-30,130);
        return v;
    }
    void throttle(int mv,uint32_t at,bool valid) {
        int value=valid?span(mv):missing;
        estimate={value,at,fastLife,value!=missing};
    }
    void inlet(unsigned raw,uint32_t at,bool valid) {
        int value=valid?temperature(raw):missing;
        air={value,at,airLife,value!=missing};
    }
};

enum class Group { None, Fast, AirSupply };
enum class Error { None, Order, Deadline, Frame, Cancelled };
struct Reply {
    uint32_t id;
    bool extended,remote;
    unsigned dlc;
    uint8_t bytes[8];
};
inline unsigned word(const uint8_t* p) {return p[0]+256u*p[1];}

// Default replay clock is milliseconds. The mixed-rate timing study uses
// microseconds to avoid rounding at the deadline. Display timestamps stay in ms.
template<unsigned ticksPerMs>
struct TimedReplay {
    static_assert(ticksPerMs==1 || ticksPerMs==1000);
    drive::Snapshot data{};
    Preview preview{};
    Error error=Error::None;
    Group waiting=Group::None;
    uint32_t start=0,opened=0,last=0;
    bool enabled=false;
    int mv=missing;
    drive::Signal rpm{};
    uint32_t fastRx=0;
    unsigned fastCount=0,slowCount=0;
    bool stop(Error reason=Error::Cancelled) {
        if(error==Error::None) error=reason;
        enabled=false;
        waiting=Group::None;
        preview={}; data={}; rpm={}; mv=missing;
        return false;
    }
    bool begin(uint32_t now) {
        if(enabled || error!=Error::None) return stop(Error::Order);
        opened=last=now;
        enabled=true;
        return true;
    }
    bool tick(uint32_t now) {
        if(!enabled) return false;
        if(now-opened>=900000u*ticksPerMs || now-last>=0x80000000u) return stop(Error::Deadline);
        last=now;
        if(waiting!=Group::None && now-start>=40*ticksPerMs) return stop(Error::Deadline);
        if(data.ecuOnline && now-fastRx>=fastLife*ticksPerMs) return stop(Error::Deadline);
        return true;
    }
    bool expect(Group g,uint32_t now) {
        if(!tick(now)) return false;
        if(waiting!=Group::None || (g!=Group::Fast && g!=Group::AirSupply))
            return stop(Error::Order);
        waiting=g; start=now;
        return true;
    }
    bool receive(const Reply& r,uint32_t now) {
        if(!tick(now)) return false;
        if(waiting==Group::None || now==start) return stop(Error::Order);
        const auto p=r.bytes;
        const bool fast=waiting==Group::Fast;
        if(!r.extended || r.remote || r.id!=0x0cbe0111u || r.dlc!=8 ||
           p[0]!=(fast?7:5) || p[1]!=0x81) return stop(Error::Frame);
        const uint32_t stamp=ticksPerMs==1?now:(now-opened)/ticksPerMs;
        if(fast) {
            fastRx=now;
            data.ecuOnline=true;
            data.coolantC={temperature(word(p+2)),stamp,fastLife,true};
            rpm={int(word(p+6)),stamp,100,true};
            mv=millivolts(word(p+4));
            preview.throttle(mv,stamp,true);
            ++fastCount;
        } else {
            // Proposed two-word response only. Ignore the two padding bytes.
            preview.inlet(word(p+2),stamp,true);
            data.batteryMv={int((word(p+4)*20000u+32767u)/65535u),stamp,airLife,true};
            ++slowCount;
        }
        waiting=Group::None;
        return true;
    }
};
using Replay=TimedReplay<1>;

// Called at most once per externally supplied simulation slot. No autonomous
// timer or hardware access. An overdue slow reading never creates catch-up slots.
struct SlotPlan {
    uint32_t next=0;
    bool initial=true;
    Group choose(uint32_t now) {
        if(initial) {
            next=now+500u;
            initial=false;
        }
        if(now-next>=0x80000000u) return Group::Fast;
        next=now+1000u;
        return Group::AirSupply;
    }
};
} // namespace study

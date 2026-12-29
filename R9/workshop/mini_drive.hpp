#pragma once
#include "../display/output.hpp"

namespace seven {
// The LCD rechecks speed during each panel transfer. Copy just the fields it
// needs while holding the parser lock. Duplicates can refresh packetAt only.
struct SpeedSample {
    uint32_t links,packetAt,fixAt;
    int mph10;
    SpeedSample(const MiniStream& s)
        :links(s.links),packetAt(s.packetAt),fixAt(s.wire.fix.at),
         mph10(s.connected && s.hasPacket && s.wire.fix.valid ? int(s.wire.fix.mph10) : -1){}
};
// Preserve the age of the oldest fragment across clock domains. The caller
// supplies the receiver and page clocks sampled at the same instant.
inline drive::Signal gpsSignal(Stage st,const SpeedSample& source,uint32_t now,uint32_t pageMs){
    const auto age=now-source.fixAt;
    if(st!=Stage::Subscribed || source.mph10<0 || now-source.packetAt>=500 || age>=500)return {};
    return {(source.mph10+5)/10,pageMs-age,500,true};
}
// One instance per LCD view. Raw fixes, logs and receiver cadence are untouched.
struct SpeedDigits {
    drive::Signal shown{};
    uint32_t sampled=0,link=0,epoch=0;
    drive::Signal update(Stage st,const SpeedSample& source,uint32_t now,uint32_t pageMs,uint32_t owner){
        auto incoming=gpsSignal(st,source,now,pageMs);
        if(drive::checked(incoming,pageMs,0,999)==drive::missing){
            *this={};
            return {};
        }
        if(link==source.links && epoch==owner && shown.fresh(pageMs)){
            // A cached digit retains the original sample time between decisions.
            if(now-sampled<100)return shown;
            const int delta=source.mph10-10*shown.value;
            if(delta>-7 && delta<7)incoming.value=shown.value;
        }
        link=source.links;epoch=owner;sampled=now;
        shown=incoming;
        return shown;
    }
};
// GPS-only commissioning uses the production selector and numeral atlas.
// Only allocate the speed region. No ECU samples are invented for other fields.
constexpr auto band=dash::boxes[1];
constexpr unsigned pixelCount=band.w*band.h;
inline int dashboardSpeed(Stage st,const MiniStream& source,uint32_t now){
    dash::Update update{};
    update.owner=dash::Owner::Driving;
    update.data.gpsMph=gpsSignal(st,source,now,now);
    return update.view(now).speed;
}
inline void paintUnconnectedEngine(uint16_t* pixels){
    const auto blank=drive::select(drive::Snapshot{},0);
    dash::Canvas{pixels,dash::boxes[2].y}.paint(blank,dash::Water|dash::Inlet);
}
inline void paintSpeed(uint16_t* pixels,int mph){
    drive::View v{};
    v.speed=mph;
    dash::Canvas{pixels,band.y}.paint(v,dash::SpeedBand);
}
}

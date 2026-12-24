#pragma once
#include "../display/output.hpp"

namespace seven {
// Preserve the age of the oldest fragment across clock domains. The caller
// supplies the receiver and page clocks sampled at the same instant.
inline drive::Signal gpsSignal(Stage st,const MiniStream& source,uint32_t now,uint32_t pageMs){
    if(st!=Stage::Subscribed || !source.receiving(now))return {};
    const int speed=source.speed10(now);
    if(speed<0)return {};
    return {(speed+5)/10,pageMs-(now-source.wire.fix.at),500,true};
}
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

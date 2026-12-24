#pragma once
#include <stdint.h>
namespace seven {
enum class Stage { Ready,Starting,Searching,Multiple,Missing,Connecting,Failed,Subscribed,Retry,Stopping,Fault };
struct Rate {
    uint32_t from=0,base=0,previous=0;
    int hz10=-1;
    bool running=false;
    void observe(uint32_t t,const MiniStream& p){
        if(!p.receiving(t)){*this={};return;}
        if(!running || p.packets<base || p.packetAt-previous>=500){
            running=true;from=previous=p.packetAt;base=p.packets;hz10=-1;return;
        }
        previous=p.packetAt;
        const auto elapsed=p.packetAt-from;
        if(elapsed>=1000){
            hz10=int((uint64_t(p.packets-base)*10000+elapsed/2)/elapsed);
            from=p.packetAt;base=p.packets;
        }
    }
};
struct View {
    const char* state;
    int mph10,hz10,battery,sats;
    bool charging;
};
inline View view(Stage stage,uint32_t now,const MiniStream& s,Rate& rate){
    const bool active=stage==Stage::Subscribed && s.receiving(now);
    if(active)rate.observe(now,s);else rate={};
    const int mph=active?s.speed10(now):-1;
    const char* name="FAULT";
    switch(stage){
    case Stage::Ready:name="READY";break;
    case Stage::Starting:name="BLE START";break;
    case Stage::Searching:name="SCANNING";break;
    case Stage::Multiple:name="MULTIPLE UNITS";break;
    case Stage::Missing:name="NOT FOUND";break;
    case Stage::Connecting:name="CONNECTING";break;
    case Stage::Failed:name="LINK FAILED";break;
    case Stage::Subscribed:name=!active?"NO DATA":mph<0?"NO GPS FIX":"3D FIX";break;
    case Stage::Retry:name="RECONNECTING";break;
    case Stage::Stopping:name="STOPPING";break;
    case Stage::Fault:name="BLE INIT FAULT";break;
    }
    return {name,mph,rate.hz10,active?s.battery:-1,active?s.sats:-1,active && s.charging};
}
}

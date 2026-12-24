#pragma once
#include <stdint.h>
namespace seven {
// The caller supplies deliberate local events and observed isolation.
// No stored choice, no interaction with the diagnostic reader.
struct Permit {
    bool independentPower,obdUnplugged,canOff,local;
    bool isolated() const {return independentPower && obdUnplugged && canOff && local;}
};
enum class Mode { Off, Mini, Joining, Online, Stopping };
struct Radio {
    Mode mode=Mode::Off;
    uint32_t began=0;
    bool select(bool wifi,uint32_t now,Permit p){
        if(mode!=Mode::Off || !p.isolated())return false;
        began=now;mode=wifi?Mode::Joining:Mode::Mini;
        return true;
    }
    void tick(uint32_t now,Permit p,bool connected){
        if(mode==Mode::Off || mode==Mode::Stopping)return;
        if(!p.isolated()){mode=Mode::Stopping;return;}
        if(mode==Mode::Joining){
            if(now-began>=15000)mode=Mode::Stopping;
            else if(connected)mode=Mode::Online;
        }else if(mode==Mode::Online && (!connected || now-began>=120000))mode=Mode::Stopping;
    }
    void stopped(bool off){if(mode==Mode::Stopping && off)mode=Mode::Off;}
};
inline bool miniName(const char* s){
    constexpr char prefix[]="RaceBox Mini S ";
    if(!s)return false;
    for(unsigned i=0;prefix[i];++i)if(*s++!=prefix[i])return false;
    for(unsigned i=0;i<10;++i){if(*s<'0'||*s>'9')return false;++s;}
    return !*s;
}
}

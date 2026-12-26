#pragma once
#include <stdint.h>
namespace seven_next {
constexpr unsigned digits(unsigned rpm){return ((rpm+25)/50)*50;}
// Logical pixels only. Caller supplies validated, fresh RPM and warning priority.
struct Revs {
    unsigned lit=0,rate=0;
    uint32_t stamp=0,start=0;
    unsigned update(uint32_t now,uint32_t at,unsigned rpm,bool allowed){
        if(!allowed || now-at>=100 || rpm<5000 || rpm>7300){
            rate=lit=0;
            return 0;
        }
        if(at-stamp>=100)rate=lit=0;
        stamp=at;
        constexpr unsigned edge[]={5000,5150,5300,5450,5600,5750,5900,
                                   6000,6125,6250,6375,6500,6650,6800,6900};
        // Keep 30 rpm of falling hysteresis inside each colour band only.
        while(lit){
            const unsigned slack=(lit==1 || lit==8 || lit==12 || lit==15)?0:30;
            if(rpm+slack>=edge[lit-1])break;
            --lit;
        }
        while(lit<15 && rpm>=edge[lit])++lit;
        const unsigned hz=rpm>=7100?3:rpm>=7000?2:0;
        if(hz!=rate){rate=hz;start=at;}
        return lit;
    }
    // Enter each stage bright. Dim to red between flashes to retain the cue.
    bool dim(uint32_t now) const {return ((now-start)%1000)*rate%1000>=500;}
};
}

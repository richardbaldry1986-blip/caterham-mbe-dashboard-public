#pragma once
#include <stdint.h>
// Logical pixels only. No strip driver or default activation.
namespace trial {
struct Ramp {
    uint32_t onset,full,maximum,count,hysteresis;
    bool valid() const {
        return onset>hysteresis && full>onset && maximum>=full && maximum<=65535 &&
               count>=2 && count<=64 && full-onset>=count-1 &&
               hysteresis<(full-onset)/(count-1);
    }
    unsigned threshold(unsigned index) const {
        return onset+((full-onset)*index+count-2)/(count-1);
    }
};
struct Cue {
    unsigned lit;
    uint32_t stamp;
    unsigned update(const Ramp& cfg,uint32_t now,uint32_t at,unsigned rpm,unsigned allow){
        // Require simulation enable, trusted RPM, normal ECU and no warning or prompt.
        if(!cfg.valid() || allow!=15 || !rpm || rpm>cfg.maximum || now-at>=100){
            lit=0;return 0;
        }
        if(lit && at-stamp>=100)lit=0;
        stamp=at;
        if(lit>cfg.count)lit=0;
        while(lit && rpm+cfg.hysteresis<cfg.threshold(lit-1))--lit;
        while(lit<cfg.count && rpm>=cfg.threshold(lit))++lit;
        return lit;
    }
};
}
extern "C" unsigned shift(trial::Cue* s,const trial::Ramp* cfg,uint32_t now,uint32_t at,
                          uint32_t rpm,unsigned allow){
    return s->update(*cfg,now,at,rpm,allow);
}

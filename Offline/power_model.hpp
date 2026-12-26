#pragma once
#include <stdint.h>
namespace trial {
// Logical state only. Inputs are observations supplied by the offline harness.
// No PM1 setup, automatic arming, wireless operation, flash write or bus command.
enum Phase : unsigned { Dark, Settling, Listening, Observing, Replay, Closing, Parked, Locked };
enum Event : unsigned { Tick, Reset, Observe, ApproveReplay, Complete, Stop, Finalised };
enum PowerBits : unsigned { Rail=1, Key=2, Source=4, Cranking=8, Fault=16, Stationary=32,
                            Link=64, IsolatedService=128 };
struct Lifecycle {
    Phase phase;
    uint32_t since,epoch;
    bool pending,clean;
    void enter(Phase next,uint32_t t){
        if(next==phase)return;
        if(next==Closing){pending=true;clean=false;}
        if(next==Settling || next==Dark || next==Locked || next==Closing)++epoch;
        phase=next;since=t;
    }
    void step(uint32_t t,unsigned flags,Event action){
        const bool on=flags&Key,rail=flags&Rail;
        if(!rail){pending=false;enter(Dark,t);return;}
        if(action==Reset){
            pending=false;phase=Dark;
            enter(on?Settling:Parked,t);
            return;
        }
        if(phase==Dark){enter(on?Settling:Parked,t);return;}
        if(phase==Closing){
            if((flags&Fault) || !(flags&Source) || t-since>=500){
                pending=false;enter(Locked,t);
            }else if(action==Finalised){
                pending=false;clean=true;enter(on?Locked:Parked,t);
            }
            return;
        }
        if(!on){
            if(phase==Locked){enter(Parked,t);return;}
            if(phase!=Parked)enter(Closing,t);
            return;
        }
        if(phase==Locked)return;
        if(phase==Parked){enter(Settling,t);return;}
        if(!(flags&Source) || (flags&(Fault|IsolatedService)) || action==Stop){
            enter(Closing,t);return;
        }
        if(phase==Settling){
            if(flags&Cranking)since=t;
            else if(t-since>=500)enter(Listening,t);
            return;
        }
        if(phase==Listening && action==Observe){enter(Observing,t);return;}
        if(phase==Observing){
            if(t-since>=120000){enter(Closing,t);return;}
            if(!(flags&Cranking) && (flags&Stationary) && (flags&Link) && action==ApproveReplay){
                clean=false;enter(Replay,t);
            }
            return;
        }
        if(phase==Replay && (action==Complete || (flags&Cranking) ||
           !(flags&Stationary) || !(flags&Link) || t-since>=605000))enter(Closing,t);
    }
};
}
extern "C" unsigned powerStep(trial::Lifecycle* s,uint32_t t,unsigned flags,unsigned action){
    s->step(t,flags,trial::Event(action));
    return unsigned(s->phase)|(s->pending?256:0)|(s->clean?512:0);
}

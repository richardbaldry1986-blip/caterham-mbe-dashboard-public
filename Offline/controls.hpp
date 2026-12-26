#pragma once
#include "power_model.hpp"
// Pure controls for the laptop-free rehearsal. No transport or diagnostic API.
namespace seven_next {
using namespace trial;
struct Standalone {
    Lifecycle machine{};
    unsigned last=0, press=0, observed=0, generation=0;
    bool released=false, held=false, haveClock=false, paired=false;
    void cancel(){held=released=false;}
    // "Link" represents local supervision in this model only. It is not
    // substituted for a serial heartbeat in the commissioned firmware.
    unsigned tick(unsigned now,unsigned flags,bool down,Event action){
        const bool gap=haveClock && (now<last || now-last>250);
        haveClock=true;last=now;
        const auto before=machine.phase;
        if(gap || action==Reset || action==Stop || !(flags&Key) || !(flags&Rail))cancel();
        // External events cannot inject observation approval or bypass a hold.
        Event e=(action==Stop || action==Reset || action==Finalised || action==Complete)?action:Tick;
        if(gap && before==Replay && e!=Reset)e=Stop;
        const unsigned needed=Key|Rail|Source|Link|Stationary;
        const bool ready=!gap && (flags&needed)==needed &&
                         !(flags&(Fault|Cranking|IsolatedService));
        if(e==Tick && before==Listening && ready)e=Observe;
        if(before==Observing){
            if(!ready || e!=Tick){observed=now;cancel();}
            else if(now-observed>=1000){
                if(!down){
                    if(held && now-press>=2000 && now-press<5000)e=ApproveReplay;
                    held=false;released=true;
                }else if(released && !held){held=true;press=now;}
                else if(held && now-press>=5000)cancel();
            }
        }
        machine.step(now,flags,e);
        if(machine.phase!=before || action==Reset){
            ++generation;cancel();observed=now;paired=false;
        }
        return machine.phase;
    }
    // Stale frames and callbacks cannot cross a reset, closure or power cut.
    unsigned sequence=0,stamp=0;
    bool accept(unsigned token,unsigned number,unsigned at){
        if(machine.phase!=Replay || generation!=token || at<machine.since ||
           at>last || last-at>=750 || !number ||
           (paired && (number<=sequence || at<=stamp)))return false;
        paired=true;sequence=number;stamp=at;return true;
    }
    bool visible()const{return machine.phase==Replay && paired && last-stamp<750;}
};
struct Layout {
    bool road=false,seen=false;
    unsigned changed=0,last=0;
    // Call with a new or still-fresh qualified fix from the Mini S receiver.
    // Never use the dwell timer to keep an expired speed on screen.
    unsigned update(unsigned now,bool fresh,bool engineOnly){
        if(now<last || now-last>3000 || engineOnly){road=false;seen=false;changed=now;}
        last=now;
        if(engineOnly)return 0;
        if(fresh!=seen){seen=fresh;changed=now;}
        if(!fresh && now-changed>=3000)road=false;
        if(fresh && now-changed>=1500)road=true;
        return road?(fresh?2:1):0;
    }
};
}

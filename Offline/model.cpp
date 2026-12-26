#include "controls.hpp"
#include "shift.hpp"
#include "../R32/instruments.hpp"
static seven_next::Layout view;
static seven_next::Standalone state;
static trial::Cue strip;
// Proposed 15-pixel ramp for recorded data only. No LED driver is linked.
constexpr trial::Ramp ramp{5000,7000,7300,15,30};
extern "C" {
unsigned cue(unsigned now,unsigned at,unsigned rpm,unsigned ok){
    return strip.update(ramp,now,at,rpm,ok?15:0);
}
unsigned layout(unsigned now,unsigned valid,unsigned force){
    return view.update(now,valid,force);
}
unsigned step(unsigned now,unsigned flags,unsigned down,unsigned event){
    return state.tick(now,flags,down,trial::Event(event));
}
unsigned token(){return state.generation;}
unsigned accept(unsigned epoch,unsigned n,unsigned t){return state.accept(epoch,n,t);}
unsigned visible(){return state.visible();}
unsigned holding(){return state.held?state.last-state.press:0;}
unsigned ready(){return state.machine.phase==trial::Observing && state.released;}
unsigned colour(unsigned rpm){return instruments::rev(rpm);}
}

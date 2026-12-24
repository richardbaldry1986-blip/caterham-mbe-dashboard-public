#pragma once
#include <stdint.h>
namespace idleWifi {
constexpr int x=165,y=140,w=149,h=57;
inline bool eligible(bool watching,bool closed,uint32_t frames,uint32_t events,
                     bool fault,bool participating,bool ack,bool active,bool locked){
    return watching && !closed && !frames && !events && !fault && !participating &&
           !ack && !active && !locked;
}
// No startup timer. Require a fresh press inside the painted control, then
// release. A drag from outside or a change of screen cancels that press.
struct Tap {
    uint32_t epoch=0;
    bool released=false,pressed=false;
    bool sample(uint32_t visible,bool down,int px,int py){
        if(!visible || epoch!=visible){
            epoch=visible;pressed=released=false;
        }
        if(!visible)return false;
        if(!down){
            const bool select=pressed;
            pressed=false;released=true;
            return select;
        }
        if(px<x || px>=x+w || py<y || py>=y+h)pressed=false;
        else if(released)pressed=true;
        released=false;
        return false;
    }
};
template<class Display,class Label>
void draw(Display& d,Label text,uint16_t bg,uint16_t fg,uint16_t accent){
    d.fillRect(6,140,308,57,bg);
    text(12,148,2,fg,bg,"IGNITION OFF");
    text(12,173,2,fg,bg,"UNPLUG OBD");
    d.fillRoundRect(x,y,w,h,8,accent);
    text(194,157,3,bg,accent,"WI-FI");
}
}

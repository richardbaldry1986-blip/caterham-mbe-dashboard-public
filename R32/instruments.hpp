#pragma once
#include <stdint.h>
namespace instruments {
// F8 limited intake and ECU supply only. ISO-TP payload length 10,
// service 01, four offsets. Distinct from the six-offset B request.
constexpr uint8_t airSupply[2][8]={{0x10,10,1,0,0,0,0,0xf8},
                                    {0x21,0x36,0x37,0x9e,0x9f,0,0,0}};
struct Schedule {
    uint32_t slot=0,last=0;
    bool slow=false;
    void choose(uint32_t n,uint32_t us,bool eligible){
        if(n==slot)return; // preserve both fragments across a qualified first-frame miss
        slot=n;
        slow=eligible && us>=120000000 && us<177000000 && us-last>=1000000;
    }
    void accepted(uint32_t us){if(slow)last=us;}
};
inline unsigned word(const uint8_t* p){return p[0]+256u*p[1];}
enum Voltage { Normal, Low, High, Under, Over };
struct Sustain {
    uint32_t since=0;
    bool held(bool yes,uint32_t at,uint32_t duration){
        if(!yes){since=0;return false;}
        if(!since)since=at;
        return at-since>=duration;
    }
};
struct Gauges {
    uint32_t engine=0,fast=0,slow=0;
    int air=0;
    unsigned mv=0;
    bool hot=false;
    Sustain heat{},low{},high{},under{},over{},clear{};
    Voltage volts=Normal;
    void interrupt(){
        // Loss cancels pending timers. Only fresh measurements clear a latched warning.
        engine=fast=slow=0;
        heat=low=high=under=over=clear={};
    }
    void sample(uint32_t at,int tenths,unsigned rpm){
        if(!fast || at<=fast || at-fast>=750000)interrupt();
        fast=at;
        if(rpm>=600 && rpm<=1800){if(!engine)engine=at;}
        else engine=0;
        if(heat.held(tenths>=1100,at,5000001))hot=true;
        if(tenths<1070)hot=false;
    }
    bool available(uint32_t at)const{return slow && at>=slow && at-slow<2000000;}
    void auxiliary(uint32_t at,unsigned inlet,unsigned supply){
        if(!engine || at<=fast || at-fast>=750000 || at-engine<10000000 || at<=slow)return;
        if(!available(at))low=high=under=over=clear={};
        slow=at;
        air=int((inlet*160u+32767)/65535)-30;
        mv=(supply*20000u+32767)/65535;
        bool a=low.held(mv<13000,at,10000000);
        bool b=high.held(mv>14800,at,5000000);
        bool c=under.held(mv<12000,at,5000000);
        bool d=over.held(mv>15000,at,5000000);
        if(clear.held(mv>=13000 && mv<=14800,at,5000000))volts=Normal;
        if(c)volts=Under;
        else if(d)volts=Over;
        else if(a && volts!=Under)volts=Low;
        else if(b && volts!=Over)volts=High;
    }
};
constexpr uint16_t blue=0x3dff,ice=0x86ff,gold=0xfde3,red=0xf800,white=0xffff;
inline uint16_t coolant(int t){return t<600?blue:t<800?ice:t<1050?white:t<1100?gold:red;}
inline uint16_t rate(unsigned hz10){return hz10>=180?0x07e0:hz10>=150?0xffe0:0xfd20;}
inline uint16_t rev(unsigned rpm){return rpm<5000?white:rpm<6000?0x07e0:rpm<6500?0xffe0:rpm<7000?0xfd20:red;}
}

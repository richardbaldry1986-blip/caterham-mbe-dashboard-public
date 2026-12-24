#pragma once
#include <stdint.h>
namespace seven {
// Single local USB message. Never echo any part of it.
struct StationInput {
    uint8_t data[98]{};
    unsigned n=0;
    enum Result {More,Ready,Invalid};
    void clear(){
        volatile uint8_t* p=data;
        for(unsigned i=0;i<sizeof data;++i)p[i]=0;
        n=0;
    }
    Result feed(uint8_t b){
        if(n>=sizeof data || (!n && b!=0xa4) ||
           (n==1 && (!b || b>32)) || (n==2 && (b<8 || b>63)) ||
           (n>=3 && !b) || (n>=3u+data[1] && (b<32 || b>126))){
            clear();return Invalid;
        }
        data[n++]=b;
        return n>=3 && n==3u+data[1]+data[2]?Ready:More;
    }
};
}

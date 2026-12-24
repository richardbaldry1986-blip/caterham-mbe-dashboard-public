#pragma once
#include <stdint.h>
#include <string.h>
namespace release {
constexpr uint32_t revision=29,slot=0x330000;
constexpr char marker[]="SEVEN-C5-OTA1-R29;";
inline uint32_t number(const uint8_t* p){
    return (uint32_t(p[0])<<24)|(uint32_t(p[1])<<16)|(uint32_t(p[2])<<8)|p[3];
}
inline bool manifest(const uint8_t* p){
    return !memcmp(p,"K162-C5-330000V1",16) && number(p+16)>revision &&
        number(p+16)<=9999 && number(p+20)>=4096 && number(p+20)<=slot &&
        p[56]>=8 && p[56]<=72;
}
inline bool layout(uint32_t here,uint32_t next,uint32_t a,uint32_t b){
    return a==slot && b==slot && ((here==0x10000 && next==0x340000) ||
        (here==0x340000 && next==0x10000));
}
}

#pragma once
#include <stdint.h>
namespace home {
inline bool permits(bool automatic,uint8_t selected,uint8_t requested){
    return selected==requested && (requested=='L' || (!automatic && requested=='U'));
}
struct Retry {
    uint32_t since=0,wait=0;
    unsigned failures=0;
    void failed(uint32_t now){
        since=now;wait=1000u<<failures;
        if(failures<5)++failures;
    }
    bool due(uint32_t now)const{return uint32_t(now-since)>=wait;}
};
enum class Action {None,Start,Stop,Online};
struct Link {
    Retry retry;
    uint32_t began=0;
    bool joining=false,online=false;
    Action tick(uint32_t now,bool allowed,bool connected){
        if(!allowed){
            bool active=online || joining;
            *this={};
            return active?Action::Stop:Action::None;
        }
        if(joining || online){
            if(connected){
                joining=false;online=true;retry={};
                return Action::Online;
            }
            if(joining && uint32_t(now-began)<15000)return Action::None;
            joining=online=false;
            retry.failed(now);
            return Action::Stop;
        }
        if(!retry.due(now))return Action::None;
        began=now;joining=true;
        return Action::Start;
    }
};
}

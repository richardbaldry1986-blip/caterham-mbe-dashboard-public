#pragma once
// Include the original A1 motion.hpp once before this header. Single consumer.
// No radio, requests, configuration writes or retained location history.
namespace seven {
struct MiniStream {
    aux::Mini wire{};
    uint32_t firstByte=0, epoch=0, packets=0, accepted=0, bad=0, repeats=0, backwards=0;
    int battery=-1,sats=0,heading=-1,ax=0,ay=0,az=0;
    uint32_t checksums=0,expired=0;
    uint32_t packetAt=0;
    bool hasPacket=false,hasFix=false;
    uint32_t links=0,fixLinks=0;
    bool known=false,connected=false,charging=false;
    static int axis(const uint8_t* p){return int16_t(unsigned(p[0])+256u*p[1]);}
    void link(bool up) {
        wire={};connected=up;hasPacket=hasFix=false;
        // Preserve epoch across a reconnect to this same device.
        battery=heading=-1;sats=ax=ay=az=0;charging=false;
    }
    bool receiving(uint32_t now) const {return connected && hasPacket && now-packetAt<500;}
    int speed10(uint32_t now) const {
        return connected && wire.fix.fresh(now,500)?int(wire.fix.mph10):-1;
    }
    void feed(uint8_t value,uint32_t now){
        if(!connected)return;
        if(wire.len && now-firstByte>=500){wire.len=0;wire.fix.valid=false;++bad;++expired;}
        if(!wire.len)firstByte=now;
        const auto prior=wire.fix;
        const unsigned n=wire.len;
        wire.feed(value,now);
        if(wire.fix.bad!=prior.bad){
            ++bad;++checksums;wire.fix.valid=false;
            // A1 retained a possible start of the next packet.
            return;
        }
        if(n!=87 || wire.len)return;
        ++packets;
        const uint8_t* p=wire.buf+6;
        const uint32_t t=aux::Mini::le(p);
        // These describe the receiver, even with no position solution.
        if(!hasPacket)++links;
        hasPacket=true;packetAt=firstByte;
        sats=p[23];battery=p[67]&127;if(battery>100)battery=-1;
        charging=p[67]&128;
        if(wire.fix.lost!=prior.lost){wire.fix.valid=false;return;}
        constexpr unsigned week=604800000;
        const auto delta=(t+week-epoch)%week;
        if(known && (!delta || delta>=week/2)){
            wire.fix=prior;
            if(!delta)++repeats;
            else{++backwards;wire.fix.valid=false;}
            return;
        }
        if(!hasFix){++fixLinks;hasFix=true;}
        known=true;epoch=t;++accepted;
        // Use the oldest fragment for freshness. No renewed clock on duplicates.
        wire.fix.at=firstByte;
        const auto h=aux::Mini::le(p+52);
        heading=(p[21]&32) && h<36000000?int(h/1000):-1;
        ax=axis(p+68);ay=axis(p+70);az=axis(p+72);
    }
};
}

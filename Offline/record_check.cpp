// Host-only fake notifications. Synthetic settings and counts.
#include "recorder.hpp"
#include <stdio.h>
using namespace rb;
#define CHECK(x) do{if(!(x)){printf("FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(0)
int main(){
    Controller c;
    Decoder d;
    Hold h;
    uint32_t t=0;
    auto feed=[&](unsigned id,const uint8_t* body,unsigned n,bool corrupt=false){
        uint8_t msg[88]={181,98,255,uint8_t(id),uint8_t(n),0};
        memcpy(msg+6,body,n);
        for(unsigned i=2;i<n+6;++i){msg[n+6]+=msg[i];msg[n+7]+=msg[n+6];}
        if(corrupt)msg[n+7]^=4;
        for(unsigned i=0;i<n+8;++i)d.feed(c,msg[i],t+i/10);
        t+=12;
    };
    auto state=[&](int event){uint8_t p[12]={uint8_t(event)};feed(38,p,12);};
    auto status=[&](int on,int used=5,int security=0){
        uint8_t p[12]={uint8_t(on),uint8_t(used),uint8_t(security)};
        feed(34,p,12);
    };
    const uint8_t ack[]={255,37};
    const uint8_t query[]={181,98,255,34,0,0,33,98};
    uint8_t profile[12]={0,1,7,0,17,5,33,0,22,0,11,1};
    auto ask=[&](){auto f=c.next(t,true);return f.size==8 && !memcmp(f.data,query,8);};
    auto press=[&](unsigned ms){
        h.tick(c,false,false,t);h.tick(c,true,true,t+1);t+=1+ms;h.tick(c,false,false,t);
    };
    auto submit=[&](bool start){
        press(1600);
        auto q=c.next(t,true);
        if(q.size!=8 || q.data[3]!=37 || c.next(t,true).size)return false;
        profile[0]=!start;
        feed(37,profile,12);
        auto f=c.next(t,true);
        return f.size==20 && f.data[3]==37 && f.data[6]==start &&
            !memcmp(profile+1,f.data+7,11) && !c.next(t,true).size;
    };
    CHECK(!c.next(t,true).size);
    c.link(true,t);CHECK(!c.next(t,false).size && ask());
    status(0);CHECK(c.offer()==Action::Start);
    h.tick(c,true,true,t);t+=2000;h.tick(c,false,false,t);
    CHECK(c.phase==Phase::Idle);
    press(1499);CHECK(c.phase==Phase::Idle);
    h.tick(c,true,true,t);t+=1700;h.tick(c,true,false,t);h.tick(c,false,false,t);
    CHECK(c.phase==Phase::Idle);
    CHECK(submit(true));feed(2,ack,2);state(2);
    CHECK(ask());status(1);CHECK(!strcmp(c.label(),"PAUSED"));
    c.link(false,t);CHECK(!c.next(t,true).size);
    c.link(true,t);CHECK(ask());status(1);
    CHECK(!strcmp(c.label(),"ARMED") && c.offer()==Action::Stop);
    state(1);CHECK(ask());status(1);CHECK(!strcmp(c.label(),"REC"));
    CHECK(submit(false));state(0);feed(2,ack,2);
    CHECK(ask());status(0);CHECK(!strcmp(c.label(),"IDLE"));
    CHECK(submit(true));t+=2501;CHECK(ask());status(1);
    CHECK(!strcmp(c.label(),"ARMED") && !c.next(t,true).size);
    CHECK(submit(false));feed(3,ack,2);CHECK(ask());status(1);
    CHECK(c.denied && c.offer()==Action::Stop);
    c.link(true,t);CHECK(ask());status(0,100);CHECK(c.offer()==Action::None);
    c.link(true,t);CHECK(ask());status(0,1,1);CHECK(c.offer()==Action::None);
    c.link(true,t);CHECK(ask());status(0);
    h.tick(c,true,true,t);t+=1600;c.link(false,t);c.link(true,t);
    CHECK(ask());status(0);h.tick(c,false,false,t);CHECK(!c.next(t,true).size);
    press(1550);CHECK(c.next(t,true).size==8);
    profile[0]=0;feed(37,profile,12,true);CHECK(ask());status(0);
    press(1550);CHECK(c.next(t,true).size==8);
    profile[0]=1;feed(37,profile,12);CHECK(ask());status(1);
    press(1550);CHECK(c.next(t,true).size==8);
    feed(37,profile,12);CHECK(!c.next(t,false).size);CHECK(ask());status(0);
    CHECK(submit(true));feed(2,ack,2);CHECK(ask());status(1);
    CHECK(!strcmp(c.label(),"ARMED"));
    uint8_t gps[80]={};memcpy(gps+8,query,8);
    feed(1,gps,80);CHECK(!c.next(t,true).size);
    puts("PASS parked hold, status, settings preservation, ACK/event ordering, reconnect, locked/full, expiry, damage, NACK and no duplicate Start");
}

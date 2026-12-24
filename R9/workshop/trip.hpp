#pragma once
#include <nvs.h>
namespace trip {
// Deliberate post-session save only. No coordinates, identifiers or USB data.
struct Sample {
    uint32_t ms,rx,bad;
    int16_t mph10,hz10;
    int8_t battery;
    int16_t sats;
    uint16_t links;
};
constexpr unsigned capacity=120;
struct Engine {
    uint32_t pair,replyUs;
    int16_t coolant10;
    uint16_t mv,rpm;
};
struct History{
    uint32_t version=1,count=0;
    Sample rows[capacity]{};
    Engine engine[capacity]{};
};
static History history{};
static uint32_t last=0;
static bool saved=false;
static void reset(){history.version=1;history.count=0;last=millis()-1000;saved=false;}
static void observe(uint32_t now,const seven::MiniStream& s,const seven::View& v){
    if(now-last<1000)return;
    last=now;
    history.rows[history.count++%capacity]={now,s.packets,s.bad,int16_t(v.mph10),
        int16_t(v.hz10),int8_t(v.battery),int16_t(v.sats),uint16_t(s.links)};
}
static void combined(uint32_t now,const seven::MiniStream& s,const seven::View& v,
                     const dash::PairedB& pair,unsigned rpm){
    if(!pair.count || now-last<1000)return;
    const auto i=history.count%capacity;
    history.version=2;
    observe(now,s,v);
    history.engine[i]={pair.count,pair.replyUs,int16_t(pair.tenths),uint16_t(pair.mv),uint16_t(rpm)};
}
static size_t bytes(const History& h){
    const unsigned n=h.count<capacity?h.count:capacity;
    return h.version==2?offsetof(History,engine)+sizeof(Engine)*n:offsetof(History,rows)+sizeof(Sample)*n;
}
static bool save(){
    if(saved || !history.count)return saved;
    nvs_handle_t h;
    if(nvs_open("seven_log",NVS_READWRITE,&h)!=ESP_OK)return false;
    const size_t n=bytes(history);
    saved=nvs_set_blob(h,"latest",&history,n)==ESP_OK && nvs_commit(h)==ESP_OK;
    nvs_close(h);
    return saved;
}
static bool load(History& history){
    nvs_handle_t h;
    if(nvs_open("seven_log",NVS_READONLY,&h)!=ESP_OK)return false;
    size_t n=sizeof history;
    const auto result=nvs_get_blob(h,"latest",&history,&n);
    nvs_close(h);
    return result==ESP_OK && (history.version==1 || history.version==2) && history.count && n==bytes(history);
}
}

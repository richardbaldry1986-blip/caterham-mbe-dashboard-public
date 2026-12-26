#pragma once
#include <stdint.h>
#include <string.h>
// One instance per BLE link. Call under the existing Mini RX lock.
// The worker owns all writes. Notifications and touch only update state.
namespace rb {
enum class Action:uint8_t {None,Start,Stop};
enum class Phase:uint8_t {Offline,Query,Status,Idle,Profile,Submit,Ack};
struct Frame {uint8_t data[20];unsigned size;};
struct Controller {
    Phase phase=Phase::Offline;
    Action intent=Action::None;
    bool enabled=false,locked=false,full=false,denied=false;
    uint8_t observed=0,used=0,profile[12]{};
    uint32_t since=0,revision=0;
    void move(Phase p,uint32_t now){phase=p;since=now;++revision;}
    void link(bool on,uint32_t now){
        enabled=locked=full=denied=false;observed=used=0;intent=Action::None;
        move(on?Phase::Query:Phase::Offline,now);
    }
    void inspect(uint32_t now){
        intent=Action::None;move(Phase::Query,now);
    }
    Action offer() const {
        if(phase!=Phase::Idle || locked)return Action::None;
        return enabled?Action::Stop:full?Action::None:Action::Start;
    }
    const char* label() const {
        if(phase==Phase::Offline)return "NO CONTROL";
        if(phase!=Phase::Idle)return intent==Action::Start?"STARTING":intent==Action::Stop?"STOPPING":"CHECKING";
        if(locked)return "LOCKED";
        if(!enabled)return full?"FULL":"IDLE";
        return observed==2?"PAUSED":observed==1?"REC":"ARMED";
    }
    bool select(Action a,uint32_t token,uint32_t now){
        if(a==Action::None || a!=offer() || token!=revision)return false;
        denied=false;asked=false;intent=a;move(Phase::Profile,now);return true;
    }
    void uncertain(uint32_t now){
        observed=0;denied=true;inspect(now);
    }
    void receive(uint8_t id,const uint8_t* p,unsigned n,uint32_t now){
        if(phase==Phase::Offline)return;
        if(id==0x26 && n==12 && p[0]<=2){
            observed=p[0];enabled=observed!=0;++revision;
            // An unsolicited change invalidates any unsent action.
            if(phase!=Phase::Ack)inspect(now);
        }else if(id==0x22 && n==12 && phase==Phase::Status && p[1]<=100){
            enabled=p[0]!=0;used=p[1];locked=(p[2]&3)==1;full=used==100;
            if(!enabled)observed=0;
            move(Phase::Idle,now);
        }else if(id==0x25 && n==12 && phase==Phase::Profile && asked){
            if(now-since>=2500 || p[0]>1 || bool(p[0])!=enabled || (intent==Action::Start)!=(!enabled)){
                uncertain(now);return;
            }
            memcpy(profile,p,12);profile[0]=intent==Action::Start;
            move(Phase::Submit,now);
        }else if((id==2 || id==3) && n==2 && p[0]==255 && p[1]==0x25 &&
                 (phase==Phase::Ack || (phase==Phase::Profile && id==3))){
            denied=id==3;inspect(now);
        }
    }
    Frame next(uint32_t now,bool live,bool holding=false){
        Frame f{};
        if(phase==Phase::Offline)return f;
        if(!live){
            if(phase!=Phase::Query)uncertain(now);
            return f;
        }
        if(phase==Phase::Idle && !holding && now-since>=30000){
            inspect(now);
        }
        if((phase==Phase::Status || phase==Phase::Ack || phase==Phase::Profile) && now-since>=2500)
            uncertain(now);
        if(phase==Phase::Submit && now-since>=500)uncertain(now);
        const bool send=phase==Phase::Submit;
        if(!send && phase!=Phase::Query && !(phase==Phase::Profile && !asked))return f;
        f.size=send?20:8;f.data[0]=181;f.data[1]=98;f.data[2]=255;
        f.data[3]=phase==Phase::Query?0x22:0x25;
        if(send){
            f.data[4]=12;memcpy(f.data+6,profile,12);move(Phase::Ack,now);
        }else if(phase==Phase::Query){asked=false;move(Phase::Status,now);}
        else asked=true;
        for(unsigned i=2;i<f.size-2;++i){
            f.data[f.size-2]+=f.data[i];f.data[f.size-1]+=f.data[f.size-2];
        }
        return f;
    }
    bool asked=false;
};
struct Hold {
    bool released=false;
    uint32_t start=0,token=0;
    Action pending=Action::None;
    void tick(Controller& c,bool down,bool inside,uint32_t now){
        if(!down){
            if(pending!=Action::None && now-start>=1500 && now-start<6000)c.select(pending,token,now);
            pending=Action::None;released=true;return;
        }
        if(released && inside){pending=c.offer();start=now;token=c.revision;}
        released=false;
        if(!inside || token!=c.revision || now-start>=6000)pending=Action::None;
    }
};
// Control sidecar. Recognise whole live frames too so payload bytes are never commands.
struct Decoder {
    uint8_t buf[88]{};
    unsigned len=0;
    uint32_t first=0;
    void feed(Controller& c,uint8_t v,uint32_t now){
        if(len && now-first>=500)len=0;
        if(!len)first=now;
        buf[len++]=v;
        if(buf[0]!=181 || (len>1 && buf[1]!=98) || (len>2 && buf[2]!=255) ||
           (len>=6 && (buf[4]>80 || buf[5]))){
            len=v==181?1:0;buf[0]=181;return;
        }
        if(len<6 || len<8u+buf[4])return;
        uint8_t a=0,b=0;
        for(unsigned i=2;i<len-2;++i){a+=buf[i];b+=a;}
        if(a==buf[len-2] && b==buf[len-1])c.receive(buf[3],buf+6,buf[4],now);
        else if(buf[3]!=1)c.uncertain(now);
        len=0;
    }
};
}

// Portable offline model. All inputs are replay values. No CAN, BLE or storage.
#include <stdint.h>
namespace track {
struct Course {
    int32_t lat,lon; // gate midpoint, degrees E7
    float east,north,metres; // forward unit vector, expected lap length
    float scale; // metres per E7 longitude
    void local(int32_t a,int32_t b,float& x,float& y) const {
        x=float(int64_t(b)-lon)*scale;
        y=float(int64_t(a)-lat)*.011132f;
    }
};
constexpr unsigned slots=16,bins=321; // 20 m splits, up to 6.4 km
Course book[slots];
struct Run {
    int index=-1;
    unsigned last=0,start=0,count=0,best=0,previous=0,peak=0,rpm=0;
    int coolant=-999,delta=0;
    float along=0,across=0,distance=0;
    unsigned speed=0,split=0,refCount=0;
    bool fresh=false,timing=false,hasDelta=false;
    uint32_t splits[2][bins];
    unsigned current=0;
    void loss(){fresh=timing=hasDelta=false;}
    void feed(unsigned t,int32_t lat,int32_t lon,unsigned mmps,bool good){
        if(index<0 || !good || mmps>134112){loss();return;}
        const auto &c=book[index];
        float x,y;c.local(lat,lon,x,y);
        if(x*x+y*y>25000000){loss();return;}
        float a=x*c.east+y*c.north,b=y*c.east-x*c.north;
        if(fresh && t<=last)return;
        if(fresh && t-last>200)loss();
        if(mmps>peak)peak=mmps;
        if(fresh){
            unsigned dt=t-last;
            float step=(speed+mmps)*.0000005f*dt;
            float da=a-along,db=b-across;
            if(da*da+db*db>(step+5)*(step+5))loss();
            if(fresh && timing){
                float end=distance+step;
                while(split+1<bins && (split+1)*20<=end && step>0){
                    ++split;
                    splits[current][split]=last-start+unsigned(dt*(split*20-distance)/step);
                    hasDelta=split<=refCount;
                    if(hasDelta)delta=int(splits[current][split])-int(splits[current^1][split]);
                }
                distance=end;
            }
            if(fresh && along<0 && a>=0 && da>0 && mmps>5000){
                float fraction=-along/da,side=across+fraction*db;
                unsigned cross=last+unsigned(dt*fraction+.5f);
                if(side>=-14 && side<=14 && (!timing || cross-start>=30000)){
                    if(timing && distance>=.90f*c.metres && distance<=1.10f*c.metres){
                        previous=cross-start;++count;
                        if(!best || previous<best){
                            best=previous;refCount=split;current^=1;
                        }
                    }
                    start=cross;split=0;distance=(1-fraction)*step;
                    timing=true;hasDelta=false;
                }
            }
        }
        last=t;speed=mmps;along=a;across=b;fresh=true;
    }
};
Run run;
enum State {Unknown,Ready,Starting,Recording,Stopping,Locked,Full,Paused};
State state=Unknown;
unsigned sent=0;
// Offline packet fixture only. No transport. A future adapter must read
// the user's configuration before offering any change to these defaults.
uint8_t packet[20];
unsigned encode(unsigned command){
    constexpr uint8_t profile[]={1,0,31,0,109,5,30,0,30,0,44,1};
    unsigned n=command?12:0;
    packet[0]=181;packet[1]=98;packet[2]=255;packet[3]=n?0x25:0x22;
    packet[4]=n;packet[5]=0;
    for(unsigned i=0;i<n;i++)packet[6+i]=command==1?profile[i]:0;
    uint8_t a=0,b=0;
    for(unsigned i=2;i<n+6;i++){a+=packet[i];b+=a;}
    packet[6+n]=a;packet[7+n]=b;
    return n+8;
}
}
using namespace track;
extern "C" {
unsigned footprint(){return sizeof(book)+sizeof(run)+sizeof(state)+sizeof(sent)+sizeof(packet);}
unsigned query(){return encode(0);}
int octet(unsigned i){return i<8u+packet[4]?packet[i]:-1;}
unsigned course(unsigned i,int lat,int lon,float east,float north,float metres,float scale){
    if(i>=slots || !(metres>0 && metres<=6400 && scale>0 && scale<=.01114f &&
        east*east+north*north>.99f && east*east+north*north<1.01f))return 0;
    book[i]={lat,lon,east,north,metres,scale};return 1;
}
// Return a mask, never auto-select even a unique result.
unsigned nearby(int lat,int lon,unsigned accuracyMm,unsigned ageMs){
    if(!accuracyMm || accuracyMm>25000 || ageMs>=500)return 0;
    unsigned mask=0;
    for(unsigned i=0;i<slots;++i)if(book[i].metres){
        float x,y;book[i].local(lat,lon,x,y);
        if(x*x+y*y<=2250000)mask|=1u<<i;
    }
    return mask;
}
unsigned choose(unsigned i){
    if(i>=slots || !book[i].metres || state!=Ready)return 0;
    run.loss();run.count=run.best=run.previous=run.peak=run.rpm=run.refCount=0;
    run.coolant=-999;run.index=i;return 1;
}
// Adapter normalises 0x22 active to 1. Only a 0x26 pause yields 2.
// An ACK alone never establishes recording.
unsigned status(unsigned active,unsigned used,unsigned security){
    if(active!=1)run.loss();
    if(used>100 || active>2){run.loss();return state=Unknown;}
    if(active)return state=active==2?Paused:Recording;
    return state=(security&3)==1?Locked:used==100?Full:Ready;
}
unsigned request(unsigned now,unsigned start){
    if(start && state==Ready && run.index>=0)state=Starting;
    else if(!start && (state==Recording || state==Paused))state=Stopping;
    else return 0;
    sent=now;return encode(start?1:2);
}
unsigned poll(unsigned now,unsigned connected){
    if(!connected || ((state==Starting || state==Stopping) && now-sent>=2500)){
        state=Unknown;run.loss();
    }
    return state;
}
void sample(unsigned t,int lat,int lon,unsigned speed,unsigned valid){
    if(state!=Recording){run.loss();return;}
    run.feed(t,lat,lon,speed,valid);
}
void engine(unsigned rpm,int coolant,unsigned valid){
    if(state!=Recording)return;
    if((valid&1) && rpm>run.rpm)run.rpm=rpm;
    if((valid&2) && coolant>run.coolant)run.coolant=coolant;
}
int readout(unsigned k){
    switch(k){
    case 0:return run.count;
    case 1:return run.best;
    case 2:return run.previous;
    case 3:return run.peak;
    case 4:return run.rpm;
    case 5:return run.coolant;
    case 6:return run.timing?int(run.last-run.start):-1;
    case 7:return run.hasDelta?run.delta:-999999;
    case 8:return run.fresh?int(run.speed):-1;
    default:return -1;
    }
}
}

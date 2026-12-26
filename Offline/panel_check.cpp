// Host simulation of the actual input, display and ATT submission adapter.
#include <stdio.h>
#include "recorder.hpp"
#define CHECK(x) do{if(!(x)){printf("FAIL %d: %s\n",__LINE__,#x);return 1;}}while(0)
struct String {const char* c_str()const{return "0000";}unsigned length()const{return 4;}};
static bool isolated=false,wanted=true,relink=false;
static bool parked(){return isolated;}
static uint32_t t;
static uint32_t millis(){return t;}
static int locked;
#define portENTER_CRITICAL(g) ++locked
#define portEXIT_CRITICAL(g) --locked
namespace seven {
static rb::Controller control;
static unsigned generation;
struct Receiver {bool live=true;bool receiving(uint32_t){return live;}} parser;
struct Peer {bool isConnected(){return true;} unsigned getConnId(){return 7;}} device,*peer=&device;
struct Dest {unsigned getHandle(){return 8;}} rx,*recordRx=&rx;
}
enum {mint,amber,TFT_WHITE,card,ink};
struct Display{
    void fillRect(int,int,int,int,int){}
    void fillRoundRect(int,int,int,int,int,int){}
}screen;
static char top[40],bottom[40];
static void label(int,int y,int,int,int,const char* s){strcpy(y==63?top:bottom,s);}
struct ble_gatt_error{};
struct ble_gatt_attr{};
static int sent,rc;
static uint8_t last[20];
static int ble_gattc_write_flat(unsigned conn,unsigned handle,uint8_t* data,unsigned size,
        int (*cb)(uint16_t,const ble_gatt_error*,ble_gatt_attr*,void*),void* arg){
    if(locked || conn!=7 || handle!=8 || size>20 || arg || !cb)return 9;
    memcpy(last,data,size);++sent;
    return rc;
}
#include "record_panel.hpp"
int main(){
    using namespace recorderPanel;
    identify(String{});control.link(true,t);
    pump();CHECK(!sent);
    isolated=true;pump();CHECK(sent==1 && last[3]==34);
    uint8_t info[12]={0,10},profile[12]={0,1,7};
    control.receive(34,info,12,t);draw(true);
    CHECK(strstr(top,"IDLE") && strstr(bottom,"START"));
    auto press=[](){touch(true,false,0,0);touch(true,true,120,120);t+=1600;draw(true);touch(true,false,0,0);};
    press();CHECK(strstr(bottom,"RELEASE"));
    control.receive(37,profile,12,t); // stale response before profile read
    pump();CHECK(sent==2 && last[3]==37 && last[4]==0);
    control.receive(37,profile,12,t);
    rc=1;pump();CHECK(sent==3 && last[4]==12 && last[6]==1);
    rc=0;pump();CHECK(sent==4 && last[3]==34);
    info[0]=1;control.receive(34,info,12,t);draw(true);
    CHECK(strstr(top,"ARMED") && strstr(bottom,"STOP"));
    press();pump();CHECK(sent==5 && last[4]==0);
    profile[0]=1;control.receive(37,profile,12,t);
    isolated=false;pump();CHECK(sent==5);
    t+=600;isolated=true;pump();CHECK(sent==6 && last[3]==34);
    control.receive(34,info,12,t);press();pump();
    control.receive(37,profile,12,t);pump();
    CHECK(sent==8 && last[4]==12 && last[6]==0);
    parser.live=false;pump();draw(true);
    CHECK(strstr(top,"UNKNOWN") && !locked && sent==8);
    puts("PASS simulated touch, display, nonblocking ATT, lost write, isolation, expired Stop and link loss");
}

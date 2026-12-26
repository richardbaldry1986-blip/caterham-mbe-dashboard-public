#pragma once
// Included after the workshop CAN-off predicate and existing BLE receiver.
namespace recorderPanel {
using namespace seven;
static rb::Hold hold;
static char suffix[5]{};
// ATT completion is not a recording confirmation. Only protocol replies
// advance the controller. Its own timeout handles a lost response.
static int complete(uint16_t,const ble_gatt_error*,ble_gatt_attr*,void*){return 0;}
static void identify(const String& name){
    portENTER_CRITICAL(&guard);
    memcpy(suffix,name.c_str()+name.length()-4,4);
    portEXIT_CRITICAL(&guard);
}
static void pump(){
    if(!parked() || !wanted || relink || !peer || !peer->isConnected())return;
    const auto now=millis();
    portENTER_CRITICAL(&guard);
    auto dest=recordRx;
    const auto token=generation;
    auto f=control.next(now,parser.receiving(now),hold.pending!=rb::Action::None);
    const auto revision=control.revision;
    portEXIT_CRITICAL(&guard);
    if(!f.size || !dest)return;
    portENTER_CRITICAL(&guard);
    bool current=generation==token && dest==recordRx && parser.receiving(millis()) &&
                 revision==control.revision;
    portEXIT_CRITICAL(&guard);
    // Same worker owns connection/discovery/retirement. Never block the RX lock.
    if(!current || !wanted || relink || !parked() || !peer->isConnected() ||
       ble_gattc_write_flat(peer->getConnId(),dest->getHandle(),f.data,f.size,complete,nullptr)!=0){
        portENTER_CRITICAL(&guard);
        if(generation==token)control.uncertain(millis());
        portEXIT_CRITICAL(&guard);
    }
}
static void touch(bool visible,bool down,int x,int y){
    portENTER_CRITICAL(&guard);
    if(!visible || !parser.receiving(millis()))hold={};
    else hold.tick(control,down,x>=8 && x<312 && y>=94 && y<146,millis());
    portEXIT_CRITICAL(&guard);
}
static void draw(bool visible){
    static char prior[64]{};
    if(!visible){prior[0]=0;return;}
    char id[5];
    portENTER_CRITICAL(&guard);
    auto c=control;
    auto h=hold;
    memcpy(id,suffix,5);
    const auto fresh=parser.receiving(millis());
    portEXIT_CRITICAL(&guard);
    const char* action="WAIT FOR STATUS";
    if(fresh && c.offer()!=rb::Action::None){
        action=c.offer()==rb::Action::Start?"HOLD TO START":"HOLD TO STOP";
        if(h.pending!=rb::Action::None && h.token==c.revision && millis()-h.start>=1500)
            action="RELEASE TO CONFIRM";
    }else if(c.phase==rb::Phase::Idle || c.phase==rb::Phase::Offline)action="UNAVAILABLE";
    char line[34],key[64];
    snprintf(line,sizeof line,"%.4s  %-10s %3u%% %s",id,fresh?c.label():"UNKNOWN",
             unsigned(c.used),c.denied?"?":" ");
    snprintf(key,sizeof key,"%s %s",line,action);
    if(!strcmp(prior,key))return;
    strcpy(prior,key);
    screen.fillRect(0,52,320,98,ink);
    label(14,63,2,c.enabled?amber:mint,ink,line);
    screen.fillRoundRect(8,94,304,52,6,card);
    label(160-6*int(strlen(action)),112,2,TFT_WHITE,card,action);
}
}

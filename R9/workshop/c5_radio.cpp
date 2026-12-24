// Compile-only off-car adapters. No setup/loop, CAN, HTTP server or OTA.
// One persistent owner on a dedicated worker. Inputs come from local controls.
#include "mini_client.hpp"
#include <WiFi.h>
namespace seven {
static Radio owner{};
static bool station=false,disconnectSent=false,bleReleased=false;
static void stopRadio(){
    owner.mode=Mode::Stopping;
    if(station){
        WiFi.disconnect(false,false);
        owner.stopped(WiFi.mode(WIFI_OFF) && WiFi.getMode()==WIFI_OFF);
    }else{
        revoke();
        if(peer && peer->isConnected()){
            if(!disconnectSent){disconnectSent=true;peer->disconnect();}
            return;
        }
        if(!bleReleased){
            BLEDevice::deinit(false);
            peer=nullptr;
            bleReleased=true;
        }
        // Do not switch stacks in this boot. A fresh service boot is required.
    }
}
// Blocking scan/connection is confined to the isolated worker. Recheck the
// local selection and power after each blocking step. No unselected fallback.
bool selectMini(Permit (*sense)(),const char* chosen){
    if(!sense||!miniName(chosen)||!owner.select(false,millis(),sense()))return false;
    station=false;
    if(!BLEDevice::init("")){stopRadio();return false;}
    auto scan=BLEDevice::getScan();
    if(!scan){stopRadio();return false;}
    scan->setActiveScan(true);
    auto hits=scan->start(4,false);
    int match=-1;
    if(hits)for(int i=0;i<hits->getCount();++i){
        if(hits->getDevice(i).getName()!=chosen)continue;
        if(match>=0){match=-1;break;}
        match=i;
    }
    bool ok=false;
    if(match>=0 && sense().isolated()){
        auto device=hits->getDevice(match);
        ok=subscribe(device) && sense().isolated();
    }
    scan->clearResults();
    if(!ok)stopRadio();
    return ok;
}
// First radio use of a separate service boot only. Never create an AP.
// Credentials belong to the caller. No stored credentials or serial logging here.
bool beginStation(Permit p,const char* ssid,const char* password){
    if(!ssid||!*ssid||strlen(ssid)>32||!password||strlen(password)<8||
       strlen(password)>63||WiFi.getMode()!=WIFI_OFF||!owner.select(true,millis(),p))return false;
    station=true;
    WiFi.persistent(false);
    WiFi.setMinSecurity(WIFI_AUTH_WPA2_PSK);
    if(!WiFi.mode(WIFI_STA)||!WiFi.setAutoReconnect(false)||
       WiFi.begin(ssid,password)==WL_CONNECT_FAILED){stopRadio();return false;}
    return true;
}
Mode serviceTick(Permit p){
    if(owner.mode==Mode::Off)return owner.mode;
    owner.tick(millis(),p,station && WiFi.status()==WL_CONNECTED);
    if(owner.mode==Mode::Mini && (!peer||!peer->isConnected()))owner.mode=Mode::Stopping;
    if(owner.mode==Mode::Stopping && (station||!bleReleased))stopRadio();
    return owner.mode;
}
}

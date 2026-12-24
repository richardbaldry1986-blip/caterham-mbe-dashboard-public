#pragma once
#include "reconnect.hpp"
// Idle station on the off-car image only. Never run alongside a BLE session,
// provisional boot, manual pairing or update. A paired listener only reads logs.
namespace home {
static Link link;
static bool checked=false,available=false,listening=false,paired=false,unpaired=false;
static uint32_t lastAttempt=0;
static char badge[22]="";
static void status(const char* value){
    if(!strcmp(badge,value))return;
    snprintf(badge,sizeof badge,"%s",value);
    char padded[22];
    snprintf(padded,sizeof padded,"%-20.20s",value);
    label(195,19,1,link.online?mint:muted,0,padded);
}
static bool finished(){
    if(!listening)return true;
    switch(transfer::state.load()){
        case transfer::State::Idle:case transfer::State::Listen:
        case transfer::State::Receive:case transfer::State::Review:return false;
        default:listening=false;lastAttempt=millis();return true;
    }
}
static bool suspend(){
    if(!finished()){
        transfer::cancel=true;
        return false;
    }
    link={};
    paired=false;
    if(service::running || service::initialised || service::net)
        if(!service::shutdownRadio()){fail("WI-FI RESET REQUIRED");return false;}
    status("TAP FOR VIEW");
    return true;
}
static void tick(){
    if(!checked){
        checked=true;
        available=profile::load(service::input)==profile::Status::Saved;
        service::input.clear();
    }
    if(!available){status("WI-FI SETUP");return;}
    bool up=false;
    esp_netif_ip_info_t ip{};
    if(service::running && esp_netif_is_netif_up(service::net) &&
       esp_netif_get_ip_info(service::net,&ip)==ESP_OK && ip.ip.addr){
        wifi_ap_record_t ap{};
        up=esp_wifi_sta_get_ap_info(&ap)==ESP_OK;
    }
    // Drain a cancelled listener before resetting or reusing its TLS state.
    if(!finished() && (!up || transfer::cancel)){
        transfer::cancel=true;
        status("WI-FI RETRY");return;
    }
    auto action=link.tick(millis(),true,up);
    if(action==Action::Start){
        status("WI-FI JOINING");
        if(profile::load(service::input)==profile::Status::Saved && service::join(true))return;
        service::input.clear();
        link.joining=false;link.retry.failed(millis());
        action=Action::Stop;
    }
    if(action==Action::Stop){
        if(!service::shutdownRadio()){fail("WI-FI RESET REQUIRED");return;}
        status("WI-FI RETRY");paired=false;return;
    }
    if(action!=Action::Online)return;
    if(!listening && !unpaired && millis()-lastAttempt>=1000){
        lastAttempt=millis();
        paired=profile::logKey(false,transfer::key);
        unpaired=!paired;
        if(paired){
            transfer::prepare(true);transfer::enrol=false;transfer::operation='L';
            listening=xTaskCreate(transfer::worker,"saved logs",16384,nullptr,1,nullptr)==pdPASS;
            if(!listening)mbedtls_platform_zeroize(transfer::key,sizeof transfer::key);
        }
    }
    char msg[24];
    if(listening && transfer::state==transfer::State::Listen)snprintf(msg,sizeof msg,"LOG " IPSTR,IP2STR(&ip.ip));
    else if(listening)snprintf(msg,sizeof msg,"WI-FI ONLINE");
    else snprintf(msg,sizeof msg,"%s",paired?"LOG RETRY":"WI-FI ONLINE");
    status(msg);
}
}

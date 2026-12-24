#pragma once
#include "station_input.hpp"
#include "esp_wifi.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "esp_log.h"

// Manual off-car transfers share the station driver with the idle log service.
#include "profile.hpp"
#include "transfer.hpp"
#include "local_setup.hpp"
namespace service {
static seven::StationInput input{};
static seven::Radio radio{};
static esp_netif_t* net=nullptr;
static bool busy=false,review=false,aborting=false;
static unsigned received=0;
static uint32_t held=0;
static const char* reason="CANCELLED";
static bool selected=false,initialised=false,running=false,released=false,finished=false;
static uint32_t entered=0,reported=0,returnAt=0;
static bool returning=false;
static const char* state="WAIT";
static void show(const char* next,const char* hint){
    state=next;
    screen.fillScreen(ink);
    label(12,18,2,mint,ink,"R29  WI-FI   CAN OFF");
    label(12,76,3,TFT_WHITE,ink,state);
    label(12,135,2,muted,ink,hint);
    label(12,198,2,amber,ink,returning?"DASHBOARD IN 4s":finished?"RESET FOR DASHBOARD":"TAP TO CANCEL");
    reported=millis()-1000;
}
static profile::Status stored=profile::Status::Empty;
static bool reuse=false,remember=false,usbSaved=false,confirmErase=false;
static const char* saveNotice=nullptr;
static void menu(){
    screen.fillScreen(ink);
    label(12,8,2,mint,ink,"R29  WI-FI   CAN OFF");
    label(12,31,1,muted,ink,"WAIT  /  USB OR CHOOSE LOG OR UPDATE");
    if(stored==profile::Status::Saved)
        label(12,55,2,TFT_WHITE,ink,reuse?"USE SAVED  >  CHANGE":"USE NEW   >   SAVED");
    else label(12,55,2,muted,ink,stored==profile::Status::Error?"PROFILE UNAVAILABLE":"NEW NETWORK");
    if(!reuse)label(12,104,2,remember?mint:muted,ink,remember?"[X] SAVE":"[ ] SAVE");
    if(stored!=profile::Status::Empty)
        label(158,104,2,amber,ink,confirmErase?"CONFIRM ERASE":"FORGET");
    label(12,164,2,mint,ink,"LOG         UPDATE");
    label(12,209,2,amber,ink,"CANCEL");
}
static void select(){
    transfer::prepare(false);transfer::enrol=false;
    selected=true;
    entered=millis();
    stored=profile::load(input);
    input.clear();
    reuse=stored==profile::Status::Saved;
    menu();
}
static bool shutdownRadio();
static void stop(const char* why){
    if(busy){
        aborting=true;reason=why;transfer::cancel=true;return;
    }
    entry.clear();input.clear();
    mbedtls_platform_zeroize(transfer::key,sizeof transfer::key);
    const bool off=shutdownRadio();
    finished=true;
    returning=off && !strcmp(why,"LOG SENT");
    returnAt=millis();
    show(off?"OFF":"RESET REQUIRED",why);
    if(saveNotice)label(12,165,2,muted,ink,saveNotice);
}
static bool shutdownRadio(){
    radio.mode=seven::Mode::Stopping;
    bool off=true;
    if(running){
        esp_wifi_disconnect();
        off=esp_wifi_stop()==ESP_OK;
    }
    if(initialised)off=(esp_wifi_deinit()==ESP_OK) && off;
    if(net && off)esp_netif_destroy_default_wifi(net);
    radio.stopped(off);
    if(off){net=nullptr;running=false;initialised=false;}
    return off;
}
static bool join(bool automatic=false){
    // The operator confirms USB supply and unplugged OBD via the selection
    // gesture. Only the TX pin state is electrically observable.
    if(!automatic && !radio.select(true,millis(),{selected,selected,parked(),selected}))return false;
    esp_log_level_set("wifi",ESP_LOG_NONE);
    esp_log_level_set("esp_netif_handlers",ESP_LOG_NONE);
    static bool ready=false;
    if(!ready && esp_netif_init()!=ESP_OK)return false;
    ready=true;
    const auto rc=esp_event_loop_create_default();
    if(rc!=ESP_OK && rc!=ESP_ERR_INVALID_STATE)return false;
    net=esp_netif_create_default_wifi_sta();
    if(!net)return false;
    wifi_init_config_t cfg=WIFI_INIT_CONFIG_DEFAULT();
    cfg.nvs_enable=false;
    if(esp_wifi_init(&cfg)!=ESP_OK)return false;
    initialised=true;
    if(esp_wifi_set_storage(WIFI_STORAGE_RAM)!=ESP_OK ||
       esp_wifi_set_mode(WIFI_MODE_STA)!=ESP_OK)return false;
    wifi_config_t config{};
    config.sta.threshold.authmode=WIFI_AUTH_WPA2_PSK;
    config.sta.pmf_cfg.capable=true;
    config.sta.scan_method=WIFI_ALL_CHANNEL_SCAN;
    config.sta.failure_retry_cnt=2;
    memcpy(config.sta.ssid,input.data+3,input.data[1]);
    memcpy(config.sta.password,input.data+3+input.data[1],input.data[2]);
    if(!remember)input.clear();
    const bool ok=esp_wifi_set_config(WIFI_IF_STA,&config)==ESP_OK;
    volatile uint8_t* ptr=reinterpret_cast<volatile uint8_t*>(&config);
    for(unsigned i=0;i<sizeof config;++i)ptr[i]=0;
    if(!ok || esp_wifi_start()!=ESP_OK)return false;
    running=true;
    return esp_wifi_connect()==ESP_OK;
}
static void beginJoin(bool saved){
    if(saved){
        remember=false;
        if(profile::load(input)!=profile::Status::Saved){stop("NO SAVED NETWORK");return;}
    }
    show("JOINING","WAITING FOR ADDRESS");
    if(!join())stop("JOIN ERROR");
}
static void result(){
    using transfer::State;
    auto st=transfer::state.load();
    if(st==State::Idle || st==State::Listen || st==State::Receive || st==State::Review)return;
    busy=false;
    if(aborting || !transfer::active()){stop(reason);return;}
    if(st==State::Install){
        stop("RESTARTING");
        if(radio.mode==seven::Mode::Off && parked() &&
           transfer::dest==release::destination() &&
           esp_ota_set_boot_partition(transfer::dest)==ESP_OK)esp_restart();
        show("USB REQUIRED","BOOT CHOICE FAILED");return;
    }
    stop(st==State::Done?"LOG SENT":st==State::Layout?"CHECK SLOT / LOADER":
        st==State::Signature?"SIGNATURE REJECTED":st==State::Hash?"IMAGE REJECTED":
        st==State::Write?"STAGING FAILED":"TRANSFER ENDED");
}
static void confirm(){
    if(review)return;
    review=true;released=false;state="REVIEW";
    screen.fillScreen(ink);
    char buf[48];
    snprintf(buf,sizeof buf,"R%u  /  CAN OFF",unsigned(release::number(transfer::head+16)));
    label(10,12,2,mint,ink,buf);
    label(10,50,2,muted,ink,"CHECK SHA-256");
    for(int row=0;row<2;row++){
        for(int i=0;i<16;i++)snprintf(buf+2*i,3,"%02x",transfer::head[24+row*16+i]);
        label(10,80+row*18,1,TFT_WHITE,ink,buf);
    }
    label(10,153,2,amber,ink,"TAP ABOVE TO CANCEL");
    label(10,202,2,mint,ink,"HOLD 2s TO INSTALL");
}
static void tick(){
    if(returning && millis()-returnAt>=4000)enterWorkshop();
    int32_t x,y;
    if(!finished){
        if(!screen.getTouch(&x,&y)){released=true;held=0;}
        else if(released && !running && !received && !entry.choice && y>=43 && y<145){
            released=false;
            if(y>=86 && x>=150 && stored!=profile::Status::Empty){
                if(confirmErase){stop(profile::forget()?"NETWORK FORGOTTEN":"ERASE FAILED");}
                else confirmErase=true;
            }else{
                confirmErase=false;
                if(y<86 && stored==profile::Status::Saved){reuse=!reuse;remember=false;}
                else if(y>=86 && x<150 && !reuse)remember=!remember;
            }
            if(!finished)menu();
        }
        else if(released && !running && !received && (entry.choice || (y>=150 && y<195))){
            released=false;
            if(!entry.choice && reuse){
                standalone=true;
                transfer::operation=x<160?'L':'U';
                beginJoin(true);
            }else if(entry.choice && y<40 && x>=230)stop("CANCELLED");
            else if(entry.press(x,y)){
                standalone=true;
                transfer::operation=entry.choice==localentry::Log?'L':'U';
                input.data[0]=0xa4;input.data[1]=entry.name;input.data[2]=entry.length();
                memcpy(input.data+3,entry.buf,entry.n);
                entry.clear();
                beginJoin(false);
            }else{
                if(!strcmp(state,"WAIT"))entered=millis();
                state="LOCAL";
                keyboard();
            }
        }
        else if(released && review && y>=190){
            if(!held)held=millis();
            if(millis()-held>=2000)transfer::approve=true;
        }else if(released)stop("CANCELLED");
    }
    if(!finished && !parked())stop("TX GUARD");
    if(!finished && !running){
        if(millis()-entered>=120000)stop("NO INPUT");
        while(!finished && !running && !entry.choice && Serial.available()){
            uint8_t b=Serial.read();
            if(received<34){
                if(received==0){
                    if(b!=0xa5 && b!=0xa6 && b!=0xa7)stop("INPUT ERROR");
                    usbSaved=b==0xa6;
                    remember=b==0xa7 || (b==0xa5 && remember);
                }
                else if(received==1){
                    if(b=='P' && usbSaved){transfer::operation='L';transfer::enrol=true;}
                    else if(b!='U' && b!='L')stop("INPUT ERROR");
                    else transfer::operation=b;
                }else transfer::key[received-2]=b;
                ++received;
                if(received==34 && usbSaved && !finished)beginJoin(true);
                continue;
            }
            auto result=input.feed(b);
            if(result==seven::StationInput::Invalid){stop("INPUT ERROR");break;}
            if(result==seven::StationInput::Ready){
                beginJoin(false);
            }
        }
    }
    if(!finished && running){
        esp_netif_ip_info_t ip{};
        const bool up=esp_netif_is_netif_up(net) &&
            esp_netif_get_ip_info(net,&ip)==ESP_OK && ip.ip.addr!=0;
        const auto old=radio.mode;
        // Give a manually paired transfer two further join windows without
        // repeating its operation, credentials or any staged data.
        static unsigned retries=0;
        if(old==seven::Mode::Joining && !up && millis()-radio.began>=15000 && retries<2){
            ++retries;radio.began=millis();
            esp_wifi_disconnect();esp_wifi_connect();
            show("JOINING","RETRYING NETWORK");
        }
        if(old==seven::Mode::Joining && up)radio.began=millis();
        radio.tick(millis(),{selected,selected,parked(),selected},up);
        if(radio.mode==seven::Mode::Stopping)
            stop(old==seven::Mode::Joining?"JOIN TIMEOUT":up?"TIME LIMIT":"LINK LOST");
        else if(old!=radio.mode){
            if(remember){
                saveNotice=profile::save(input)?"NETWORK SAVED":"SAVE FAILED";
                input.clear();remember=false;
            }
            show("ONLINE",transfer::operation=='L'?"LOG DOWNLOAD":"UPDATE SESSION");
            if(standalone){
                // Wi-Fi is running before requesting entropy from the hardware RNG.
                esp_fill_random(transfer::key,16);
                pairing(ip);
            }
            transfer::began=millis();
            busy=xTaskCreate(transfer::worker,"c5 transfer",16384,nullptr,1,nullptr)==pdPASS;
            if(!busy)stop("LOW MEMORY");
        }
        if(busy){
            const auto phase=transfer::state.load();
            if(!standalone && phase==transfer::State::Listen && Serial && millis()-reported>=1000)
                Serial.printf("r29 LINK " IPSTR "\n",IP2STR(&ip.ip));
            if(phase==transfer::State::Receive && codeShown){
                codeShown=false;show("PAIRED","ENCRYPTED TRANSFER");
            }
            if(phase==transfer::State::Review)confirm();
            if(phase==transfer::State::Receive && transfer::operation=='U' && strcmp(state,"STAGING"))
                show("STAGING","KEEP USB POWER ON");
            result();
        }
    }
    if(Serial && millis()-reported>=1000){
        reported=millis();
        Serial.printf("r29 WIFI CAN=OFF state=%s\n",state);
    }
    delay(10);
}
}

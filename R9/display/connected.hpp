#pragma once
// One boot owns exactly one mode. No Wi-Fi parser, TLS worker or flash
// update runs in the reader. Radio callbacks never acquire the reader mux.
static RTC_NOINIT_ATTR volatile uint32_t workshopOnce;
static constexpr uint32_t workshopMagic=0x57281ace;
static bool workshopMode=false;
static std::atomic<bool> canSave{false},saveRequested{false};
static void enterWorkshop(){
    workshopOnce=workshopMagic;
    esp_restart();
}
static void startReceiver(){
    trip::reset();
    if(xTaskCreate(worker,"mini rx",8192,nullptr,1,nullptr)==pdPASS)wanted=true;
    else stage=Stage::Fault;
}
static void attachSpeed(dash::Page& page){
    const auto source=miniSnapshot();
    const auto stamp=millis();
    const auto elapsed=page.elapsed(esp_timer_get_time());
    if(elapsed!=UINT32_MAX && wanted && !relink)
        page.acceptGps(page.epoch,seven::gpsSignal(stage,source,stamp,elapsed/1000));
}
static void offerSave(){canSave=true;}
static bool heldCorner(uint32_t duration,uint32_t& since){
    int32_t x,y;
    if(!screen.getTouch(&x,&y) || x<160 || x>=320 || y<194 || y>=240){
        since=0;return false;
    }
    if(!since)since=millis();
    return millis()-since>=duration;
}
static void accessoryTick(const dash::Page& page){
    // LCD task only. Never extend a fix across a pause or use an unpaired sample.
    static seven::Rate gpsRate{};
    if(page.owner==dash::Owner::Driving || page.owner==dash::Owner::Commissioning){
        const auto now=millis();
        if(page.pair.count && now-trip::last>=1000){
            const auto source=miniSnapshot();
            const auto sampleAt=millis();
            const auto v=seven::view(stage,sampleAt,source,gpsRate);
            const auto t=page.elapsed(esp_timer_get_time());
            if(page.screen(t).data.ecuOnline)
                trip::combined(sampleAt,source,v,page.pair,page.status.rpm);
        }
    }
    if(page.owner==dash::Owner::Stop && canSave && !saveRequested && trip::history.count){
        static bool shown=false,released=false;
        if(!shown){
            label(170,188,1,mint,card,"OBD OUT  HOLD SAVE+WIFI");
            shown=true;
        }
        int32_t x,y;
        if(!released){released=!screen.getTouch(&x,&y);return;}
        static uint32_t postHold=0;
        if(heldCorner(1800,postHold))saveRequested=true;
    }
}
void setup(){
    const bool requested=resetCause==ESP_RST_SW && workshopOnce==workshopMagic;
    workshopOnce=0;
    release::boot();
    workshopMode=release::trial || requested;
    if(workshopMode){workshopSetup();return;}
    readSlot();
    bootReader();
}
// Reader task only. Sample touch between power checks, never on the active
// acquisition path. A screen tap has no route to the command parser.
static bool idleAllowed(){
    if(!displayRunning || locked || active || ackRequested || participating || !enabled ||
       displaySource.owner!=dash::Owner::Prompt ||
       strcmp(displaySource.card.title,"r29 LISTEN ONLY"))return false;
    portENTER_CRITICAL(&mux);
    const bool allowed=idleWifi::eligible(startup.watching,startup.closed,startup.frames,
        startup.events,fault,participating,ackRequested,active,locked) && passiveRoute();
    portEXIT_CRITICAL(&mux);
    return allowed;
}
static void idleSelection(){
    static idleWifi::Tap tap;
    static uint32_t last=0;
    if(!idleButton && (active || locked || ackRequested || !displayRunning))return;
    if(millis()-last<25 && !active && !locked && !ackRequested)return;
    last=millis();
    const bool show=idleAllowed();
    if(show!=idleButton.load()){
        idleButton=show;
        tap={};
        if(!active && !locked && !ackRequested && displaySource.owner==dash::Owner::Prompt)
            displaySource.select(dash::Owner::Prompt);
        return;
    }
    if(!show)return;
    const uint32_t visible=paintedButton.load();
    if(!visible || visible!=displaySource.token){tap={};return;}
    int32_t x=0,y=0;
    const bool down=screen.getTouch(&x,&y);
    if(!tap.sample(visible,down,x,y) || paintedButton!=visible || Serial.available() || !idleAllowed())return;
    idleButton=false;
    locked=true;wanted=false;
    displaySource.prompt("OPENING WI-FI",mint);
    // Once the node is retired its counters are stable. A frame or fault
    // during the handover must not turn the tap into a deferred selection.
    const bool retired=closeNode() && txParked();
    if(retired && restoreSupply() && !fault && !startup.frames && !startup.events){
        enterWorkshop();
        return;
    }
    displaySource.title("CHECK CAN / POWER",amber);
    displaySource.prompt("RESET REQUIRED",amber);
}
void loop(){
    if(workshopMode){workshopLoop();return;}
    vehicleLoop();
    idleSelection();
    // Extra diagnostics only on a quiet passive bus. Never use reader protocol
    // prefixes or write during ACK handover or readout.
    static uint32_t nextInfo=0;
    if(displayRunning && !locked && !active && !ackRequested && !fault &&
       millis()-nextInfo>=2500 && Serial && Serial.availableForWrite()>=180){
        nextInfo=millis();
        portENTER_CRITICAL(&mux);
        const bool quiet=startup.watching && !startup.closed && !startup.frames && !startup.events;
        portEXIT_CRITICAL(&mux);
        if(quiet){
            const auto s=miniSnapshot();
            Serial.printf("ACCESSORY slot=%u valid=%u fb=%u ble=%u rx=%u bad=%u fix=%u heap=%u wifi=0 button=%u\n",
                runningSlot,unsigned(validated),unsigned(displayTask.drivingAvailable()),unsigned(stage.load()),
                unsigned(s.packets),unsigned(s.bad),unsigned(s.accepted),unsigned(ESP.getFreeHeap()),unsigned(idleButton && paintedButton==displaySource.token));
        }
    }
    if(saveRequested && canSave && locked && !active && !reportPending && !reportShort){
        canSave=false;
        wanted=false;
        if(!fault && passiveRoute() && closeNode() && txParked() && restoreSupply()){
            if(trip::save())enterWorkshop();
            displaySource.prompt("SAVE FAILED",amber);
        }else displaySource.prompt("CHECK CAN / POWER",amber);
    }
}

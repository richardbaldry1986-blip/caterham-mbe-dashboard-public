#pragma once
#include "output.hpp"
#include <M5GFX.h>
#include <esp_timer.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

namespace dash {
struct DisplayStats {
    uint32_t bursts=0,peakBurstUs=0,peakDrawUs=0;
    uint64_t pixels=0,pushUs=0;
    uint32_t drivingPeakUs=0;
};

// Static lifetime, one LCD writer. No hardware initialisation or CAN access.
class ToughOutput {
    using Painter=void (*)(M5GFX&,const Page&,int);
    M5GFX& lcd;
    Painter paint;
    void (*bandLabel)(M5GFX&);
    void (*details)(const Page&,const Panel&,uint32_t,bool);
    bool headerPainted=false;
    portMUX_TYPE mux=portMUX_INITIALIZER_UNLOCKED;
    Page page{};
    TaskHandle_t worker=nullptr;
    uint16_t* pixels=nullptr;
    Output output{};
    DisplayStats working{},published{};
    friend struct Output;
    Page latest() {
        portENTER_CRITICAL(&mux);
        Page copy=page;
        portEXIT_CRITICAL(&mux);
#ifdef CONNECTED_DASH
        if(copy.owner==Owner::Driving)attachSpeed(copy);
#endif
        return copy;
    }
    int64_t now() { return esp_timer_get_time(); }
    void status(const Page& p,int mv) { paint(lcd,p,mv); }
    bool write(int x,int y,int w,int h,const uint16_t* data) {
        if(!y) headerPainted=true;
        const bool old=lcd.getSwapBytes();
        lcd.setSwapBytes(true); // M5GFX treats uint16_t as host RGB565
        const auto start=now();
        lcd.pushImage(x,y,w,h,data);
        const auto elapsed=uint32_t(now()-start);
        working.pushUs+=elapsed;
        ++working.bursts;
        working.pixels+=w*h;
        if(elapsed>working.peakBurstUs) working.peakBurstUs=elapsed;
        lcd.setSwapBytes(old);
        if(bandLabel && y+h==150) bandLabel(lcd);
        return true; // synchronous API has no panel acknowledgement
    }
    static void run(void* arg) {
        auto& self=*static_cast<ToughOutput*>(arg);
        for(;;) {
            const auto start=self.now();
            self.output.draw(self,self.pixels);
#ifdef CONNECTED_DASH
            accessoryTick(self.latest());
#endif
            if(self.details && self.output.panel.known) {
                const auto p=self.latest();
                if(p.owner==Owner::Driving && p.epoch==self.output.panel.epoch) {
                    self.details(p,self.output.panel,p.elapsed(self.now()),self.headerPainted);
                    self.headerPainted=false;
                }
            }
            const auto elapsed=uint32_t(self.now()-start);
            if(self.output.panel.known && elapsed>self.working.drivingPeakUs)
                self.working.drivingPeakUs=elapsed;
            if(elapsed>self.working.peakDrawUs) self.working.peakDrawUs=elapsed;
            portENTER_CRITICAL(&self.mux);
            self.published=self.working;
            portEXIT_CRITICAL(&self.mux);
            // Wake for expiry even if the producer has gone silent.
            ulTaskNotifyTake(pdTRUE,pdMS_TO_TICKS(20)+1);
        }
    }
public:
    ToughOutput(M5GFX& display,Painter callback,void (*label)(M5GFX&)=nullptr,
                void (*extra)(const Page&,const Panel&,uint32_t,bool)=nullptr):
        lcd(display),paint(callback),bandLabel(label),details(extra) {}
    unsigned freeStack() const { return worker?uxTaskGetStackHighWaterMark(worker):0; }
    ToughOutput(const ToughOutput&)=delete;
    DisplayStats stats() {
        portENTER_CRITICAL(&mux);
        auto copy=published;
        portEXIT_CRITICAL(&mux);
        return copy;
    }
    bool begin(Owner initial=Owner::Commissioning,const Status& status={}) {
        if(worker || !paint || lcd.width()!=int(W) || lcd.height()!=int(H) ||
           initial==Owner::Driving) return false;
        pixels=static_cast<uint16_t*>(heap_caps_malloc(W*H*sizeof(uint16_t),
            MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
        // No PSRAM still permits the original commissioning painter.
        page.select(initial,0);
        page.status=status;
        if(xTaskCreate(run,"R9 LCD",6144,this,tskIDLE_PRIORITY+1,&worker)==pdPASS)
            return true;
        heap_caps_free(pixels);
        pixels=nullptr;
        worker=nullptr;
        return false;
    }
    // Task context after successful begin. Save the token with the request,
    // never fetch a new token to label a delayed completion.
    bool drivingAvailable() const { return pixels && worker; }
    bool current(const Page& prepared) { return latest().permits(prepared,now()); }
    uint32_t select(Owner next,int64_t armedUs,const Status& status={},PairedB first={}) {
        if(next==Owner::Driving && !drivingAvailable()) next=Owner::Commissioning;
        portENTER_CRITICAL(&mux);
        page.select(next,armedUs);
        page.status=status;
        const auto token=page.epoch;
        first.epoch=token;
        page.accept(first);
        portEXIT_CRITICAL(&mux);
        if(worker) xTaskNotifyGive(worker);
        else paint(lcd,page,drive::missing); // boot faults before task handover
        return token;
    }
    // Optional receiver publishes speed only. No access to the reader or its status.
    void submitGps(uint32_t token,drive::Signal signal) {
        if(!worker)return;
        portENTER_CRITICAL(&mux);
        page.acceptGps(token,signal);
        portEXIT_CRITICAL(&mux);
        xTaskNotifyGive(worker);
    }
    void submit(PairedB pair,const Status& status) {
        if(!worker) return;
        portENTER_CRITICAL(&mux);
        if(pair.epoch==page.epoch && (page.owner==Owner::Commissioning || page.owner==Owner::Driving)) {
            if(!pair.count || pair.count>page.highWater) page.status=status;
            page.accept(pair);
        }
        portEXIT_CRITICAL(&mux);
        xTaskNotifyGive(worker);
    }
};
}

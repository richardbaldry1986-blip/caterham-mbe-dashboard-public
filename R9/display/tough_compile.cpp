// Only the versioned R9_LIVE build is eligible for installation.
#include "reader_setup.inc"
#ifdef CONNECTED_DASH
#include "output.hpp"
#include "idle_wifi.hpp"
#include <atomic>
static std::atomic<bool> idleButton{false};
static std::atomic<uint32_t> paintedButton{0};
static void attachSpeed(dash::Page&);
static void accessoryTick(const dash::Page&);
static void startReceiver();
static void offerSave();
#endif
#include "tough.hpp"
#include "commission.hpp"

static commission::Painter statusPainter;
static void paintStatus(M5GFX&,const dash::Page&,int);
#ifdef R9_LIVE
#include "live_fields.hpp"
static void details(const dash::Page& p,const dash::Panel& panel,uint32_t t,bool repaint) {
    static commission::LiveFields fields;
    fields.draw(p,panel,t,repaint);
}
static dash::ToughOutput displayTask(screen,paintStatus,nullptr,details);
#else
static dash::ToughOutput displayTask(screen,paintStatus);
#endif
static void paintStatus(M5GFX&,const dash::Page& page,int mv) {
#ifdef CONNECTED_DASH
    paintedButton=0;
#endif
    statusPainter.draw(page,mv,[](const dash::Page& p){return displayTask.current(p);});
#ifdef CONNECTED_DASH
    if(idleButton && page.owner==dash::Owner::Prompt &&
       !strcmp(page.status.title,"r29 LISTEN ONLY") && displayTask.current(page)){
        idleWifi::draw(screen,label,ink,TFT_WHITE,mint);
        // On the next prompt restore the normal gauges, even for a footer-only change.
        statusPainter.known=false;
        statusPainter.promptPainted=false;
        paintedButton=page.epoch;
    }
#endif
}
static commission::Source<dash::ToughOutput> displaySource{displayTask};
static uint32_t displayRequest=0;
// Commissioning is the default. A compile-time choice exercises the other
// route offline without introducing a touch gesture or a serial command.
#if defined(R9_DRIVING_PREVIEW) || defined(R9_LIVE)
static constexpr bool drivingSelected=true;
#else
static constexpr bool drivingSelected=false;
#endif
#ifdef R9_LIVE
static bool displayRunning=false;
extern "C" __attribute__((noinline,noclone)) bool r9_start_display(const char* passiveTitle) {
    displaySource.title(passiveTitle,mint);
    displaySource.line("USB / MANUAL ARM ONLY",muted);
    const bool started=displayTask.begin(dash::Owner::Prompt,displaySource.card);
    // Best effort, once while passive. Do not wait for USB or add a readiness gate.
    if(started && Serial && Serial.availableForWrite()>=96)
        Serial.printf("LCD_BOOT fb=%u total=%u free=%u heap=%u\n",
            unsigned(displayTask.drivingAvailable()),unsigned(ESP.getPsramSize()),
            unsigned(ESP.getFreePsram()),unsigned(ESP.getFreeHeap()));
    return started;
}
#endif
#include "reader_loop.inc"
#ifdef CONNECTED_DASH
#include "../workshop/indoor.cpp"
#include "connected.hpp"
#endif

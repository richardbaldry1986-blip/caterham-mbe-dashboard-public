#include "esp_timer.h"
// ToughC5 + U085, r29 stationary coolant dashboard. No automatic handover.
#include <Arduino.h>
#include "timing.hpp"
#pragma once
#include <M5GFX.h>

static M5GFX screen;
static constexpr uint16_t ink=0x0862, card=0x10e4, mint=0x67d6, amber=0xfe89, muted=0xb638;
static constexpr uint16_t coolantBlue=0x6edf, readyBg=0x09c6, alertBg=0x3182;

static __attribute__((noinline,noclone)) void label(int x,int y,int size,uint16_t color,uint16_t bg,const char *s) {
  screen.setTextSize(size);
  screen.setTextColor(color,bg);
  screen.setCursor(x,y);
  screen.print(s);
}

// Font 0 occupies 6 x 8 pixels per character at size 1.
// Leave 18 full-size status characters next to the SEVEN badge.
static __attribute__((noinline,noclone)) void header(const char* mode,uint16_t color) {
  screen.startWrite();
  screen.fillRect(0,0,320,32,ink);
  screen.fillRoundRect(6,4,76,24,4,color);
  label(14,8,2,ink,color,"SEVEN");
  label(96,8,strlen(mode)<=18?2:1,color,ink,mode);
  screen.endWrite();
}

static __attribute__((noinline,noclone)) bool panel() {
  // K162 ILI9342C is native landscape.
  screen.init();
  screen.setRotation(0);
  screen.setTextWrap(false);
  if(Serial) Serial.printf("r29 DISPLAY %dx%d\n",int(screen.width()),int(screen.height()));
  return screen.getBoard()==lgfx::board_M5ToughC5;
}
static __attribute__((noinline,noclone)) void statusLayout() {
  screen.startWrite();
  screen.fillScreen(ink);
  screen.fillRoundRect(6,34,308,100,6,card);
  label(18,42,2,coolantBlue,card,"COOLANT");
  screen.fillRect(115,49,185,2,coolantBlue);
  // Draw the unit ring explicitly instead of relying on a UTF-8 glyph.
  screen.drawCircle(244,73,5,coolantBlue);
  screen.drawCircle(244,73,4,coolantBlue);
  label(257,72,5,coolantBlue,card,"C");
  screen.fillRoundRect(6,140,151,57,6,card);
  screen.fillRoundRect(163,140,151,57,6,card);
  label(16,147,2,muted,card,"RPM");
  label(173,147,2,muted,card,"THROTTLE V");
  screen.endWrite();
}

static __attribute__((noinline,noclone)) void footer(const char *msg,uint16_t color=muted) {
  const uint16_t bg=color==amber?alertBg:color==mint?readyBg:card;
  screen.startWrite();
  screen.fillRect(0,203,320,37,bg);
  screen.fillRect(0,203,4,37,color);
  label(10,213,strlen(msg)<=25?2:1,color,bg,msg);
  screen.endWrite();
}

static bool skipCoolant=false;
static __attribute__((noinline,noclone)) void gauges(bool valid,unsigned rpm=0,int temp=0,unsigned mv=0) {
  // Each field repaints five opaque characters, including the blank state.
  char a[16]="   --", b[16]="   --", c[16]="   --";
  if(valid) {
    snprintf(a,sizeof a,"%5u",rpm);
    snprintf(b,sizeof b,"%5.1f",temp/10.0);
    snprintf(c,sizeof c,"%5.3f",mv/1000.0);
  }
  screen.startWrite();
  if(!skipCoolant) label(18,67,7,TFT_WHITE,card,b);
  label(16,168,3,TFT_WHITE,card,a);
  label(173,168,3,TFT_WHITE,card,c);
  screen.endWrite();
}

// A terminal fault clears all live values.
static __attribute__((noinline,noclone)) void showSummary(const Cadence* c,uint32_t peak,uint32_t route,unsigned events) {
  screen.startWrite();
  screen.fillRect(0,32,320,171,ink);
  char row[40];
  snprintf(row,sizeof row,"Events %u  Route %u",events,route);
  label(10,39,strlen(row)<=25?2:1,(events||route)?amber:mint,ink,row);
  screen.fillRect(6,61,308,25,card);
  label(10,66,2,muted,card,"CBB         RX    FAST");
  const char *names[]={"Passive","Wait","Read"};
  for(unsigned i=0;i<3;i++) {
    // Reduce type size if either count exceeds its minimum width.
    snprintf(row,sizeof row,"%-7s %6u  %6u",names[i],c[i].count,c[i].fastSame);
    label(10,91+24*i,strlen(row)<=25?2:1,TFT_WHITE,ink,row);
  }
  if(peak) snprintf(row,sizeof row,"Peak reply %u us",peak);
  else snprintf(row,sizeof row,"No valid B reply");
  label(10,173,2,peak?mint:muted,ink,row);
  screen.endWrite();
}

// Native PNG is generated from the approved artwork by prepare.py.
// Only drawn during the initial USB power settling interval.
#include "splash_bytes.hpp"
static __attribute__((noinline,noclone)) bool drawArtwork() {
  return screen.width()==320 && screen.height()==240 &&
         screen.drawPng(startupArt,sizeof startupArt,0,0);
}
static void checkingPower() {
  statusLayout();
  header("READ B / r29",mint);
  gauges(false);
  footer("Checking power");
}

#include "driver/i2c_master.h"
#include "driver/gpio.h"
#include "esp_twai.h"
#include "esp_twai_onchip.h"
#include "esp_timer.h"
#include "soc/twaifd_struct.h"
#include "soc/twaifd_reg.h"
#include "soc/gpio_struct.h"
#include "soc/gpio_sig_map.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#if !CONFIG_IDF_TARGET_ESP32C5
#error Select M5ToughC5
#endif
#include <C5R5Link.h>
#include "interrupts.hpp"
#pragma once
#include <stdint.h>

// Read B timing policy only. No hardware access, arming, retry or CAN commands.
// Times are monotonic microseconds relative to arm, within one bounded session.
namespace adaptive {
enum Decision : uint32_t { Collect, Up, Hold, Down, Cruise, Stop };
enum Reason : uint32_t { None, Fault, Order, Deadline, Floor, Stale, Finished };
constexpr uint32_t txWindow=40000, liveLimit=500000, timeout=liveLimit+1000000, lifetime=750000, limit=18000;
static uint32_t budget=900000000;
// End on the final full interval. Reserve half a second for quiet and
// 20 ms of scheduler margin. Neither a stall nor a fault buys extra time.
static uint32_t cutoff=900000000-520000;
// Leave 10 ms between the last eligible due time and the hard send
// cutoff. A slightly late tick must still pass every send-time guard.
static uint32_t planEnd=900000000-530000;
static_assert(limit>=900000000/50000);
static void threeMinutes() {
  budget=180000000;
  cutoff=budget-520000;
  planEnd=cutoff-10000;
}
constexpr uint32_t period(uint32_t hz) { return (1000000u+hz-1)/hz; }

struct Pacer {
  uint32_t hz=10, ceiling=20, due=500000, start=0, last=0, count=0, clock=0;

  bool outstanding=false;
  bool fixed=false, gap=false, ackGap=false;
  uint32_t healthy=0, pressure=0, losses=0, totalLosses=0, why=0, lag=0;
  uint32_t older=0, newer=0, pauseAt=0;
  bool allowed() const {
    return hz==10 || (!fixed && (hz==5 || hz==15 || hz==20));
  }
  Reason reason=None;

  Decision stop(Reason why) {
    if(reason==None) reason=why;
    return Stop;
  }
  // Eligibility is advisory. The session must ALSO be armed, healthy,
  // free of queued replies, and have confirmed both parts of the last read.
  bool ready(uint32_t now) {
    if(reason!=None) return false;
    if(now<clock) {stop(Order); return false;}
    clock=now;
    if(now>=budget || (outstanding && now-start>=timeout)) {stop(Deadline); return false;}
    if(count && !outstanding && !ackGap && now-last>=lifetime) {stop(Stale); return false;}
    if(outstanding || now<due || count>=limit) return false;
    if(now>=cutoff) {stop(Deadline); return false;}
    return true;
  }
  Decision begin(uint32_t now) {
    if(!ready(now)) return stop(Order);
    start=now;
    outstanding=true;
    return Collect;
  }
  // Called only on an attributed, independently validated reply.
  __attribute__((noinline,noclone)) Decision accepted(uint32_t rx) {
    if(reason!=None || !outstanding || rx<=start || rx<clock) return stop(Order);
    const uint32_t cost=rx-start;
    if(cost>=timeout || rx>=budget) return stop(Deadline);
    if(count && cost<liveLimit && !ackGap && rx-last>=lifetime) return stop(Stale);
    outstanding=false;
    clock=last=rx;
    ++count;
    // Only here after both confirmations and a matched fresh response.
    const uint32_t slot=period(hz), late=start-due, previous=hz;
    why=(cost>=25000 ? 1u : 0u) | (late>=slot/10 ? 2u : 0u) |
        (totalLosses!=losses ? 4u : 0u) | (gap ? 8u : 0u) |
        (lag>=slot/10 ? 16u : 0u);
    // Preserve the response for attribution only. Never publish this pair.
    if(cost>=liveLimit || lag>=400000) why|=128;
    // Record every interruption. Only costly or clustered events are pressure.
    // The first start includes normal-mode qualification, not a missed slot.
    const bool handled=(why&12)!=0;
    const bool cluster=handled && older && rx-older<=2000000;
    if(handled) {
      older=cluster?0:newer;
      newer=cluster?0:rx;
    }
    const uint32_t delayUs=count==1?0:late;
    const bool severe=(why&128) || delayUs>=slot || lag>=slot ||
      (gap && pauseAt && start-pauseAt>=200000);
    const bool stress=severe || cluster || cost>=25000 || lag>=slot/10 ||
      delayUs>=(handled?50000u:slot/10);
    losses=totalLosses;
    gap=false;
    ackGap=(why&128)!=0;
    if(fixed) why|=64;
    else if(stress) {
      healthy=0;
      if(severe) {
        hz=5;
        pressure=0;
      } else if(pressure && rx-pressure<=10000000) {
        if(hz>5) hz-=5;
        pressure=0;
      } else pressure=rx;
    } else {
      if(!healthy) healthy=rx;
      if(hz<ceiling && rx-healthy>=3000000) {
        hz+=5;
        why|=32;
        healthy=rx;
        pressure=0;
      }
    }
    // Start a new slot after an overrun, never repay missed ticks.
    due=(cost+lag>=slot ? rx+lag : start)+period(hz);
    const Decision change=hz>previous ? Up : hz<previous ? Down : Collect;

    if(due>=planEnd) {
      due=start+500000;
      return stop(Finished);
    }
    return change;
  }
};
}

#include "meter.hpp"
#include "session.hpp"
#include "startup.hpp"
#pragma once
constexpr int portPM = LP_I2C_NUM_0, pm = 0x6e, hz = 100000;
constexpr uint8_t powerReg = 6, boost = 8;
static bool getPM(uint8_t reg, uint8_t *out, uint8_t count) {
  for (int i=0; i<3; ++i) {
    if (lgfx::i2c::transactionWriteRead(portPM,pm,&reg,1,out,count,hz).has_value()) return true;
    delay(10);
  }
  return false;
}
static bool setRail(bool on) {
  uint8_t cfg=0, check=0;
  if (!getPM(powerReg,&cfg,1)) return false;
  uint8_t pair[2]={powerReg, uint8_t(on ? cfg|boost : cfg&~boost)};
  if (cfg!=pair[1] && !lgfx::i2c::transactionWrite(portPM,pm,pair,2,hz).has_value()) return false;
  return getPM(powerReg,&check,1) && check==pair[1];
}
static bool readMV(uint8_t reg, unsigned &mv) {
  uint8_t data[2];
  if (!getPM(reg,data,2)) return false;
  mv=unsigned(data[0])+256U*data[1];
  return true;
}
static unsigned vin=0, rail=0;
// Preserve PM1 read retries, source exclusivity and both voltage limits.
// Record only completed reads. An unavailable measurement is not zero volts.
static const char* supplyIssue=nullptr;
static int supplyInput=-1,supplyOutput=-1,supplyFlags=-1,supplyConfig=-1;
static bool supplyFailed(const char* why) { supplyIssue=why; return false; }
static bool inputOK() {
  uint8_t flags=0;
  supplyInput=supplyOutput=supplyFlags=supplyConfig=-1;
  if(!getPM(4,&flags,1)) return supplyFailed("SOURCE_READ");
  supplyFlags=flags;
  if((flags&3)!=1) return supplyFailed("SOURCE");
  if(!readMV(0x24,vin)) return supplyFailed("VIN_READ");
  supplyInput=vin;
  return (vin>=4500 && vin<=5500) || supplyFailed("VIN_RANGE");
}
static __attribute__((noinline,noclone)) bool powered() {
  uint8_t cfg=0;
  if(!inputOK()) return false;
  if(!getPM(powerReg,&cfg,1)) return supplyFailed("BOOST_READ");
  supplyConfig=cfg;
  if(!(cfg&boost)) return supplyFailed("BOOST_OFF");
  if(!readMV(0x26,rail)) return supplyFailed("RAIL_READ");
  supplyOutput=rail;
  return (rail>=4500 && rail<=5500) || supplyFailed("RAIL_RANGE");
}

#include "guard.hpp"

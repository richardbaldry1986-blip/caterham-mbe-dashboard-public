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
  if(Serial) Serial.printf("r8r DISPLAY %dx%d\n",int(screen.width()),int(screen.height()));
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
  header("READ B / r8r",mint);
  gauges(false);
  footer("Checking power");
}

#pragma once
#include <stdint.h>
// Standalone MBE F8 B session. Time is relative to arming, in microseconds.
// No caller-supplied identifiers, offsets, page, rates or payloads.
namespace dash {
static bool adaptiveIdle=false;
static uint32_t adaptiveDue=500000;
static inline uint32_t txWindow(){return adaptiveIdle?adaptive::txWindow:250000;}
static inline uint32_t responseWindow(){return adaptiveIdle?adaptive::timeout:250000;}
constexpr uint32_t offLimit=120,idleLimit=1200;
constexpr uint32_t offDeadline=62000000,idleDeadline=605000000;
constexpr uint32_t request=0x0cbe1101, response=0x0cbe0111;
constexpr uint8_t query[2][8]={{0x10,12,1,0,0,0,0,0xf8},{0x21,0x44,0x45,0x60,0x61,0x7c,0x7d,0}};
enum Phase : uint32_t { Idle, Quiet, TxFirst, TxSecond, Await, Gap, Complete, Failed };
enum Action : uint32_t { Arm, Tick, Sent, Reply, Abort };
enum Reason : uint32_t { OK, BadOrder, Timeout, WrongFrame, Transport, EngineRunning, ClockError, NotIdle };
struct Session {
  uint32_t phase,limit,attempts,valid,now,start,confirmed,stamp,rpm;
  int32_t tenths;
  uint32_t mv,reason,peakDelay;
  bool atIdle() const { return limit==idleLimit || limit==adaptive::limit; }
  uint32_t deadline() const { return limit==adaptive::limit?adaptive::budget:atIdle()?idleDeadline:offDeadline; }
  bool fresh(uint32_t at) const {
    return phase!=Failed && phase!=Complete && valid && at>=stamp && at-stamp<750000;
  }
  void fail(Reason r) { phase=Failed; reason=r; rpm=mv=0; tenths=0; }
};
static_assert(sizeof(Session)==52);
extern "C" __attribute__((noinline,noclone)) void r7_step(Session *s, uint32_t action,
    uint32_t us,uint32_t value,const uint8_t* bytes) {
  if(s->phase==Failed || s->phase==Complete) return;
  if(us<s->now || us>s->deadline()) return s->fail(ClockError);
  s->now=us;
  if(action==Abort) return s->fail(Transport);
  if(action==Arm && s->phase==Idle && !us && (adaptiveIdle?value==adaptive::limit:(value==offLimit || value==idleLimit))) {
    s->phase=Quiet; s->limit=value; return;
  }
  if((s->phase==TxFirst || s->phase==TxSecond || s->phase==Await) &&
      us-s->start>=(s->phase==Await?responseWindow():txWindow())) return s->fail(Timeout);
  if(action==Tick && s->phase!=Idle) {
    if(s->phase==Quiet && us<500000) return;
    if(s->phase==Gap && (adaptiveIdle?us<adaptiveDue:us-s->start<500000)) return;
    if(s->phase==Quiet || s->phase==Gap) {
      if(adaptiveIdle) {
        if(us>=adaptive::cutoff || s->attempts>=s->limit) return s->fail(ClockError);
      } else if(s->attempts>=s->limit) { s->phase=Complete; return; }
      s->start=us; ++s->attempts; s->phase=TxFirst;
    }
    return;
  }
  if(action==Sent && (s->phase==TxFirst || s->phase==TxSecond)) {
    if(value!=s->phase-TxFirst) return s->fail(BadOrder);
    s->confirmed=us;
    ++s->phase;
    return;
  }
  if(action!=Reply || s->phase!=Await || us<=s->confirmed) return s->fail(BadOrder);
  if(value!=response || !bytes || bytes[0]!=7 || bytes[1]!=0x81) return s->fail(WrongFrame);
  uint32_t coolant=bytes[2]+256u*bytes[3], throttle=bytes[4]+256u*bytes[5];
  const uint32_t rpm=bytes[6]+256u*bytes[7];
  s->tenths=int((coolant*1600u+32767u)/65535u)-300;
  s->mv=(throttle*5000u+32767u)/65535u;
  // Distinct manual profiles. Never infer permission from an RPM value.
  // The idle window is a commissioning guard, not a motion detector.
  if(s->atIdle()) {
    // Only EXT may confirm an isolated excursion with the next normal poll.
    // s->rpm still belongs to the preceding validated reply.
    if((rpm<600 || rpm>1800) && (!adaptiveIdle || !rpm || !s->valid ||
        s->rpm<600 || s->rpm>1800)) return s->fail(NotIdle);
  } else if(rpm) return s->fail(EngineRunning);
  s->rpm=rpm;
  if(us-s->confirmed>s->peakDelay) s->peakDelay=us-s->confirmed;
  s->stamp=us; ++s->valid; s->phase=Gap;
}
}

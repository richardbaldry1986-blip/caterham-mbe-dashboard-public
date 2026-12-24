#pragma once
// Included in reader.hpp. Joined controllers only. Never time a query,
// confirmation, diagnostic reply, USB deadline or power check with this clock.
struct RxTime {
  static constexpr uint32_t config=(79u<<TWAIFD_TIMER_STEP_S) |
                                    TWAIFD_TIMER_UP_DN | TWAIFD_TIMER_CE;
  uint32_t initialCfg,initialClk,origin,lastStamp;
  // Largest gap in the batch-spread model. No change to Recent's 200 ms
  // freshness check, which sees the actual frame time, never a newer time.
  static constexpr int64_t maxAge=32000;
  int64_t start,priorCallback;
  bool owned,verified;
  void begin() {
    priorCallback=0;
    verified=false;
    owned=false;
    if (TWAI0.err_capt_retr_ctr_alc_ts_info.ts_bits!=31 ||
        (TWAI0.rx_status_rx_settings.val&TWAIFD_RTSOP) ||
        (TWAI0.timer_cfg.val&TWAIFD_TIMER_CE) || TWAI0.timer_int_ena.val) return;
    initialCfg=TWAI0.timer_cfg.val;
    initialClk=TWAI0.timer_clk_en.val;
    TWAI0.timer_clk_en.val=initialClk|TWAIFD_CLK_EN;
    TWAI0.timer_cfg.val=config;
    // Timestamp counter is free running. Subtract its origin modulo 2^32.
    start=esp_timer_get_time();
    origin=TWAI0.timestamp_low.val;
    owned=true;
  }
  void end() {
    if(owned) {
      TWAI0.timer_cfg.val=initialCfg;
      TWAI0.timer_clk_en.val=initialClk;
    }
    owned=verified=false;
  }
  // Derive a frame's age only with independent elapsed-time agreement.
  // An unavailable timer retains original callback timing. Once used, a
  // broken clock, impossible age or missing timestamp must end the run.
  __attribute__((always_inline)) inline bool resolve(uint64_t stamp,int64_t& at) {
    if(!owned) return true;
    const uint32_t current=TWAI0.timestamp_low.val-origin;
    const int64_t elapsed=at-start;
    const int64_t floor=priorCallback;
    if(!verified) priorCallback=at;
    if(elapsed<2000) return !verified;
    const uint32_t received=uint32_t(stamp)-origin;
    if(TWAI0.timer_cfg.val!=config || !(TWAI0.timer_clk_en.val&TWAIFD_CLK_EN) ||
       elapsed>(adaptiveIdle?905000000:610000000) || elapsed-current>32 || int64_t(current)-elapsed>32 ||
       !stamp || stamp>UINT32_MAX || received>current || received>elapsed ||
       elapsed-received>maxAge ||
       (verified ? received<=lastStamp : start+received<=floor)) return !verified;
    lastStamp=received;
    verified=true;
    at=start+received;
    return true;
  }
};
static RxTime rxTime{};
static uint32_t stampedTargets=0,callbackTargets=0,clockFaults=0;
static bool finishingAllowed=false;
static uint32_t finishedOld=0,rejectedOld=0;

// Accept only a continuation of the exact recorded pattern in the outgoing
// controller, once per change. Do not enqueue it or credit either new window.
static __attribute__((always_inline)) inline bool finishOld(
    bool target,const uint8_t* bytes,int64_t at) {
  if(!finishingAllowed || !target || fault || otherClients || enablePending || !enabled) return false;
  finishingAllowed=false;
  const auto& old=ackOnly?ackStats:startup;
  uint32_t lo,hi;
  __builtin_memcpy(&lo,bytes,4);
  __builtin_memcpy(&hi,bytes+4,4);
  const int64_t gap=at-old.previous;
  return old.closed && old.cbb && old.lo==0xff && !old.hi && lo==old.lo && hi==old.hi &&
         gap>=(ackOnly?5000:200) && gap<=100000;
}

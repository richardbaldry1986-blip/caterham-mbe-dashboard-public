#pragma once
// Included inside the reader namespace. Stop-report evidence only. All
// observations freeze before controller teardown. No FIFO read or IRQ clear.
struct RxCounts {
  int64_t at;
  uint32_t hw0,hw1,tx,seen,matched,queued,taken,status,fifo,irq;
};
struct Nearby { uint32_t dt,id,dlc,flags; };
struct RxWindow { RxCounts begin; uint32_t count; Nearby frame[4]; };
// EXT streams full reply bytes and request times. Bound only the surrounding
// traffic detail: request 1 and the last eight windows, in request order.
static constexpr unsigned tailCount=8;
static RxWindow windows[1+tailCount]{};
static unsigned lastWindow=0;
static inline __attribute__((always_inline)) RxWindow& windowFor(unsigned n) {
  return windows[n==1?0:1+(n-2)%tailCount];
}
static RxCounts traceEnd{};
static uint32_t traceIndex=0,replySeen=0,replyQueued=0,replyDequeued=0;
// Task with mux held. Only compare hardware counts on supported, stable
// snapshots with no pending FIFO traffic. A delta cannot identify a frame.
static void takeCounts(RxCounts& c) {
  c.at=esp_timer_get_time();
  c.status=TWAI0.status.val;
  const bool hardware=c.status&TWAIFD_STCNT;
  if(hardware) c.hw0=TWAI0.rx_fr_ctr.val;
  c.seen=normalRx;
  c.matched=replySeen;
  c.queued=replyQueued;
  c.taken=replyDequeued;
  c.fifo=TWAI0.rx_status_rx_settings.val;
  c.irq=TWAI0.int_stat.val;
  if(hardware) {
    c.tx=TWAI0.tx_fr_ctr.val;
    c.hw1=TWAI0.rx_fr_ctr.val;
  }
}
// Inside onRx's existing critical section. Log just ID and metadata for
// the first four frames within 4 ms of starting a request. No payloads.
static inline __attribute__((always_inline)) void traceRx(int64_t at,uint32_t id,uint32_t dlc,uint32_t flags) {
  if(id==response) ++replySeen;
  if(!traceIndex) return;
  RxWindow& w=windowFor(traceIndex);
  const int64_t dt=at-w.begin.at;
  if(dt<0 || dt>4000) return;
  const uint32_t pos=w.count++;
  if(pos<4) w.frame[pos]={uint32_t(dt),id,dlc,flags};
}
static void printCounts(unsigned n,const RxCounts& c) {
  Serial.printf("RXCOUNT n=%u us=%llu hw0=%u hw1=%u tx=%u seen=%u matched=%u queued=%u taken=%u status=%X fifo=%X irq=%X\n",
    n,(unsigned long long)c.at,c.hw0,c.hw1,c.tx,c.seen,c.matched,c.queued,c.taken,c.status,c.fifo,c.irq);
}
static void dumpReplyTrace() {
  for(unsigned n=1;n<=lastWindow;n++) {
    if(n==2 && lastWindow>1+tailCount) n=lastWindow-tailCount+1;
    const auto& w=windowFor(n);
    printCounts(n,w.begin);
    for(unsigned j=0;j<w.count && j<4;j++) {
      const auto& f=w.frame[j];
      Serial.printf("NEAR n=%u total=%u dt=%u id=%X dlc=%u flags=%X\n",
        n,w.count,f.dt,f.id,f.dlc,f.flags);
    }
  }
  if(traceEnd.at) printCounts(0,traceEnd);
}

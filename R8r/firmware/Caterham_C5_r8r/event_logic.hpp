#pragma once
#include <stdint.h>

// ESP32-C5, IDF 5.5.4. interrupts.hpp checks this contract against the SDK.
namespace c5 {
constexpr uint32_t TxOk=2, Warning=4, Overrun=8, State=16, Arb=32, Bus=64,
                   Full=256, Rx=1024, TxDone=2048, Sources=Bus|Full|Overrun|Arb;
// Raw frame-received and FIFO-not-empty can accompany either error.
// The HAL reads the register after pre. RX can arrive between the reads.
// Never strip TX success, warning, state, overflow, bus or other fault bits.
constexpr uint32_t RxDone=1, RxEvent=512;
constexpr bool interruptPair(uint32_t pre,uint32_t hal,uint32_t raw,uint32_t events) {
  return (pre&~(RxDone|Rx))==raw && (hal&~RxEvent)==events &&
         (!(pre&Rx) || (hal&RxEvent));
}
constexpr bool lost(uint32_t pre,uint32_t hal) {
  return interruptPair(pre,hal,Arb|TxDone,256|1024);
}
constexpr bool receiveFault(uint32_t pre,uint32_t hal) {
  return interruptPair(pre,hal,Bus,128);
}
// ALI plus failed TX completion identifies the loss. ALC_BIT is
// diagnostic only. SRR and IDE have no defined bit index. Read B is
// extended data, so it cannot lose on the final (dominant) RTR bit.
constexpr bool lossCapture(uint32_t capture, unsigned history) {
  unsigned field=(capture>>21)&7, code=capture&255;
  return field>=1 && field<=4 && !(capture&0xf00) &&
         (code==0x1f || (history && code==history));
}
struct Sample {
  uint32_t irq, counters, capture;
  constexpr uint32_t rec() const { return counters&511; }
  constexpr uint32_t tec() const { return (counters>>16)&511; }
  constexpr uint32_t type() const { return (capture>>5)&7; }
};

// This is also exercised with a simulated register bank. One interrupt
// read. Clear only the original snapshot, never a second sample.
template<class Bank>
__attribute__((always_inline)) inline constexpr Sample take(Bank& b) {
  const uint32_t irq=b.readIrq();
  const uint32_t counters=b.readCounters();
  const uint32_t capture=(irq&Bus) ? b.readCapture() : 0;
  if (irq&Overrun) b.clearOverrun();
  b.clearIrq(irq);
  return {irq,counters,capture};
}

// Preserve the IDF event interface for RX, state, TX bookkeeping and faults.
// No TX scheduling or mode changes here.
constexpr uint32_t events(Sample a,uint32_t state) {
  uint32_t e=0;
  if (a.irq&Rx) e|=512;
  if (a.irq&TxDone) e|=(a.irq&TxOk) ? 5120 : 1024;
  if (a.irq&(Bus|Full|Overrun)) e|=128;
  if (a.irq&Arb) e|=256;
  if (a.irq&(Warning|State)) {
    uint32_t limit=state&255;
    if (state&(1u<<18)) e|=1;
    else if (state&(1u<<17)) e|=32;
    else if (a.rec()>=limit || a.tec()>=limit) e|=8;
    else e|=64;
  }
  return e;
}
constexpr uint32_t flags(Sample a) {
  // Never assign a stale error code to a buffer-only interrupt.
  uint32_t f=(a.irq&Arb) ? 1u : 0u;
  if (a.irq&Bus) {
    const auto t=a.type();
    if (t==0) f|=2;
    if (t==2) f|=4;
    if (t==3) f|=16;
    if (t==4) f|=8;
  }
  return f;
}
}

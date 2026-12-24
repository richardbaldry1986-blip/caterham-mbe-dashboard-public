// Included inside reader.hpp. No re-enable or counter reset.
// ISR and task share these fields under the existing mux.
struct Trial {
  int64_t event, zero, qualified, first, last;
  uint32_t errors, priorTx;
  uint32_t epoch, targets, lastTargets;
  bool discontinuity;
};
static Trial trial{};
// Preserve each admitted IRQ separately. Only the latest uninterrupted
// window can qualify. Never reset the controller or the request clock.
struct Early { int64_t irq,event,clear,qualified; uint32_t capture,status; };
constexpr unsigned earlyCapacity=32;
static Early early[earlyCapacity]{};
// An isolated interruption in a fully accounted EXT gap. Preserve trial and the
// first error trace. No resets of controller counters or request clocks.
struct GapCheck {
  int64_t at,zero,first,last,qualified;
  uint32_t number,epoch,base,targets,tx;
  bool bus,invalid;
  NormalTrace trace;
};
constexpr unsigned gapCapacity=128;
static GapCheck pauseRx{}, priorGap[gapCapacity-1]{};
static uint32_t gapCount=0, priorBus=0;
static volatile bool gapOpen=false;
static inline unsigned nominalErrors() { return trial.errors+priorBus+unsigned(pauseRx.bus); }
static inline bool paused() { return pauseRx.at && !pauseRx.qualified; }
constexpr int64_t admissionUs=200000, clearUs=50000, settleUs=750000;
constexpr uint32_t invalidStatus=TWAIFD_DOR|TWAIFD_TXS|TWAIFD_EWL|
  TWAIFD_PEXS|TWAIFD_RXPE|TWAIFD_TXPE|TWAIFD_TXDPE;

// EXT has one deadline per stage. The first request clock never restarts.
constexpr int64_t firstLimit=3000000;
static inline __attribute__((always_inline)) bool receiveCode(uint32_t capture) {
  const unsigned code=capture&255;
  // Stuff errors through CRC, CRC errors and fixed delimiter/EOF form errors.
  // Neither an ACK error nor a bit error is eligible.
  return (code>=0x80 && code<=0x84) || code==0x24 || code==0x25 || code==0x45 || code==0x46;
}
static inline __attribute__((always_inline)) bool receiveEvent(const NormalTrace& t,uint32_t flags) {
  return (adaptiveIdle ? c5::receiveFault(t.pre,t.events) :
    (t.events==TWAI_HAL_EVENT_BUS_ERR && t.pre==c5::Bus)) &&
    (adaptiveIdle?receiveCode(t.capture):(t.capture&255)==0x83) &&
    flags==c5::flags({c5::Bus,t.counters,t.capture}) && t.counters==1 &&
    (t.status&0x1ffff)==(TWAIFD_STCNT|TWAIFD_RXS|TWAIFD_EFT|TWAIFD_TXNF);
}
// A second IRQ needs its own trace, one new hardware count and evidence
// of clearance of the previous event. Never rely on the first IRQ twice.
static inline __attribute__((always_inline)) bool candidate(int64_t now,uint32_t flags) {
  const auto& t=lastError;
  const bool again=trial.event && adaptiveIdle && trial.zero>trial.event &&
    !trial.discontinuity && trial.epoch==recent.epoch && t.at>trial.zero &&
    (!trial.qualified || t.at>trial.qualified) && recent.count && recent.last<=t.at &&
    t.at-recent.last<Recent::maxGap && normalLast>trial.zero && t.at-normalLast<50000;
  const bool joining=adaptiveIdle && idleRequested && qualifiedAck && !armedAt && run.phase==Idle && !run.limit && !issued &&
    joinedAt>0 && t.at>=joinedAt && now-joinedAt<3000000 &&
    (again || ((recent.state(now)==Recent::Gathering || recent.state(now)==Recent::Ready) &&
      recent.count && recent.last<=t.at)) &&
    normalCbb>0 && normalFirst>=joinedAt && normalLast<=t.at && t.at-normalLast<50000;
  const bool armed=(adaptiveIdle?qualifiedAck:!ackStats.events) && run.limit==(adaptiveIdle?adaptive::limit:idleLimit) &&
    run.phase==Quiet && armedAt>0 && t.at>=armedAt && now-armedAt<(adaptiveIdle?firstLimit:admissionUs) &&
    (again || (recent.state(now)==Recent::Ready && recent.epoch==stageEpoch));
  return active && enabled && participating && !locked && !ackOnly && !enablePending &&
    !fault && !fastFault && !routeProblem && !clockFaults && !otherClients &&
    (!trial.event || again) && trial.errors<earlyCapacity && !rejected.kind && !firstFailedTx.events &&
    idleRequested && (joining || armed) &&
    !attempted && !run.attempts && !run.valid && !acceptedParts && !confirmedParts &&
    !replySeen && !replyQueued && rxTime.verified &&
    now>=t.at && (adaptiveIdle || now-t.at<=100) &&
    receiveEvent(t,flags) && t.tx==0x8888 &&
    TWAI0.tx_fr_ctr.val==0 && TWAI0.err_norm_err_fd.val==trial.errors+1;
}

// Task only, with mux held. Never regard a second interrupt or counter jump as benign.
static inline bool trialRegisters() {
  return !(TWAI0.status.val&invalidStatus) &&
    (TWAI0.status.val&TWAIFD_STCNT) && TWAI0.err_norm_err_fd.val==nominalErrors() &&
    !(TWAI0.int_stat.val&(c5::Sources|c5::State|c5::Warning|TWAIFD_OFI_INT_ST));
}

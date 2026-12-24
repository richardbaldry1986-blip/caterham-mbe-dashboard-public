// Only proven losses on fully attributed EXT reads. The ISR can mark a candidate only.
// Hardware retransmissions stay disabled. No callback issues a command.
struct Arbitration {
  int64_t lost;
  uint32_t number,part,priorTx,priorRx,retry,done;
};
static Arbitration arb{};
static uint32_t lastReceiveCode=0;
static bool retryGrant=false;
// Drain old losses between pairs. 128 slots cover more than one
// complete 40 ms exchange at the minimum 350 us retry separation.
constexpr unsigned lossSlots=128;
static Arbitration priorLoss[lossSlots]{};
static uint32_t archived=0, exportedLoss=0;
static inline Arbitration& lossAt(unsigned index) {return priorLoss[index%lossSlots];}
static bool emitLoss(const Arbitration& a) {
  int n=Serial.printf("PRIOR n=%u part=%u lost=%llu prior_tx=%u retry=%u done=%u\n",
    a.number,a.part,(unsigned long long)a.lost,a.priorTx,a.retry,a.done);
  return n==sizeof("PRIOR n= part= lost= prior_tx= retry= done=\n")-1+
    digits(a.number)+digits(a.part)+digits(a.lost)+digits(a.priorTx)+digits(a.retry)+digits(a.done);
}
static inline unsigned retries() { return archived+unsigned(arb.done!=0); }
static inline bool distinctLoss(int64_t now) {
  if(!arb.lost) return true;
  if(archived-exportedLoss>=lossSlots || !arb.retry || !arb.number) return false;
  if(!arb.done) return run.attempts==arb.number && run.phase==TxFirst+arb.part &&
    arb.priorTx==confirmedParts && now>armedAt+arb.retry;
  return now>armedAt+arb.done && (run.valid>=arb.number ||
    (run.attempts==arb.number && !arb.part && run.phase==TxSecond));
}
static inline bool gapEligible(int64_t now) {
  return gapOpen && adaptiveIdle && idleRequested && active && participating && enabled &&
    !ackOnly && !locked && !enablePending && !fault && !fastFault && !routeProblem &&
    !clockFaults && !otherClients && !rejected.kind && rxTime.verified &&
    (!pauseRx.at || (gapCount+1<gapCapacity && pauseRx.qualified && !pauseRx.invalid &&
      pauseRx.epoch==stageEpoch && run.valid>pauseRx.number && now>pauseRx.qualified)) &&
    (!trial.event || trial.qualified) && (!arb.lost || arb.done) &&
    run.phase==Gap && run.limit==adaptive::limit && run.valid && run.valid==run.attempts &&
    streamed==run.valid && pace.count==run.valid && !pace.outstanding && pace.reason==adaptive::None &&
    now>armedAt+run.stamp && now-armedAt-run.stamp<adaptive::lifetime-Recent::span && now-armedAt<adaptive::planEnd-Recent::span &&
    replySeen==run.valid && replyQueued==run.valid && replyDequeued==run.valid &&
    confirmedParts==2*run.valid && issued==acceptedParts && issued==confirmedParts+retries() &&
    TWAI0.tx_fr_ctr.val==confirmedParts && recent.epoch==stageEpoch && recent.state(now)==Recent::Ready;
}
static inline bool gapError(int64_t now,uint32_t flags) {
  const auto& t=lastError;
  return gapEligible(now) && t.at>armedAt+run.stamp && t.at<=now &&
    receiveEvent(t,flags) && (t.tx==0x8888 || t.tx==0x8884) &&
    TWAI0.err_norm_err_fd.val==nominalErrors()+1;
}
static inline void beginPause(int64_t now,bool bus) {
  gapOpen=false;
  if(pauseRx.at) {
    priorGap[gapCount++]=pauseRx;
    priorBus+=unsigned(pauseRx.bus);
    pauseRx={};
  }
  pauseRx.at=now;
  pauseRx.bus=bus;
  if(bus) pauseRx.trace=lastError;
  pauseRx.number=run.valid;
  pauseRx.tx=confirmedParts;
  pauseRx.epoch=recent.epoch;
}
// A cleared receive event leaves one nominal error in hardware history.
// It must still be the original, qualified trial. Never erase that evidence.
static inline __attribute__((always_inline)) bool lossHistory(const NormalTrace& t) {
  if(paused() || TWAI0.err_norm_err_fd.val!=nominalErrors()) return false;
  if(pauseRx.at && (pauseRx.invalid || pauseRx.epoch!=stageEpoch ||
     pauseRx.qualified>=t.at || pauseRx.targets<40)) return false;
  if(trial.event && !(!trial.priorTx && !trial.discontinuity &&
     (pauseRx.at || trial.epoch==stageEpoch) && trial.zero>trial.event && trial.qualified>trial.zero &&
     trial.lastTargets>=40 && trial.qualified<=armedAt+entryAt(0).sent[0] &&
     trial.qualified<t.at && firstError.at<=trial.event && c5::receiveFault(firstError.pre,firstError.events) &&
     firstError.counters==1 && receiveCode(firstError.capture))) return false;
  if(!nominalErrors() && !archived && firstError.at!=(arb.lost?arb.lost:t.at)) return false;
  return c5::lossCapture(t.capture,nominalErrors()?lastReceiveCode:0);
}
static inline __attribute__((always_inline)) bool arbCandidate(int64_t now,uint32_t flags) {
  const auto& t=lastError;
  return adaptiveIdle && idleRequested && run.limit==adaptive::limit && active && participating &&
    !locked && enabled && !enablePending && !ackOnly && distinctLoss(t.at) && (!ackStats.events || qualifiedAck) &&
    !fault && !fastFault && !otherClients && !routeProblem && !clockFaults && !rejected.kind &&
    rxTime.verified && recent.state(now)==Recent::Ready && recent.epoch==stageEpoch &&
    attempted && armedAt>0 && run.attempts==run.valid+1 && run.valid<adaptive::limit &&
    (run.phase==TxFirst || run.phase==TxSecond) && confirmedParts==2*run.valid+(run.phase-TxFirst) &&
    issued==confirmedParts+archived+unsigned(arb.lost!=0)+1 && replySeen==run.valid && replyQueued==run.valid && replyDequeued==run.valid &&
    lossHistory(t) && t.at>armedAt+entryAt(run.valid).sent[run.phase-TxFirst] &&
    now>=t.at && now-armedAt<run.start+txWindow() && c5::lost(t.pre,t.events) &&
    // The linked C5 HAL retains the last bus-error flags on a pure
    // arbitration IRQ. Accept that precise history only after qualification.
    (!flags || (nominalErrors() && flags==c5::flags({c5::Bus,1,lastReceiveCode}))) && !t.counters && t.tx==0x8886 &&
    (t.status&invalidStatus)==0 && (t.status&TWAIFD_STCNT) &&
    !TWAI0.rec_tec.val && TWAI0.tx_fr_ctr.val==confirmedParts;
}
// Called again at the hardware boundary under mux. The other frame must
// have arrived, the failed frame must still be absent from the TX count.
static inline __attribute__((always_inline)) bool retryReady(int64_t now) {
  return arb.lost && !arb.retry && !arb.done && now>=arb.lost+350 &&
    // Include power verification in the original exchange budget. Never restart it.
    now-armedAt<run.start+txWindow() &&
    run.attempts==arb.number && run.phase==TxFirst+arb.part && normalRx>arb.priorRx &&
    // Require actual fresh non-diagnostic traffic when RX shared the IRQ.
    (!(lastError.events&c5::RxEvent) ||
      (recent.last>armedAt+(archived && lossAt(archived-1).number==arb.number && lossAt(archived-1).part==arb.part ? lossAt(archived-1).retry : entryAt(run.valid).sent[arb.part]) && recent.last<=now)) &&
    confirmedParts==arb.priorTx && acceptedParts==confirmedParts+archived+1 && issued==acceptedParts &&
    TWAI0.tx_fr_ctr.val==confirmedParts && !TWAI0.rec_tec.val && lastError.at==arb.lost && lossHistory(lastError) &&
    (TWAI0.status.val&TWAIFD_STCNT) && !otherClients && !fault && !fastFault &&
    !clockFaults && !routeProblem && !rejected.kind && replySeen==run.valid &&
    replyQueued==run.valid && replyDequeued==run.valid && run.valid==pace.count &&
    (!run.valid || run.fresh(uint32_t(now-armedAt)));
}

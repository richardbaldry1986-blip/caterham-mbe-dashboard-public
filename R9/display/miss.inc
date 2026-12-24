// Only a failed FIRST submission, before any parameter bytes. No callback
// sends, no HAL retry, no new arm. The failed slot lives in gap history.
static inline __attribute__((always_inline)) bool firstMiss(int64_t now,uint32_t flags) {
  const auto& t=lastError;
  // A retry can itself miss ACK. It must be this slot's first frame,
  // issued after an attributed loss and before this ACK interrupt.
  const bool retry=arb.lost && !arb.done;
  if(retry && (arb.number!=run.attempts || arb.part || arb.priorTx!=confirmedParts ||
      !arb.retry || arb.lost<=armedAt+entryAt(run.valid).sent[0] ||
      armedAt+arb.retry<arb.lost+350 || armedAt+arb.retry>=t.at)) return false;
  return adaptiveIdle && idleRequested && active && participating && enabled &&
    !ackOnly && !locked && !enablePending && !fault && !fastFault && !routeProblem &&
    !clockFaults && !otherClients && !rejected.kind && rxTime.verified && qualifiedAck &&
    (!trial.event || trial.qualified) &&
    (!pauseRx.at || (pauseRx.qualified &&
      !pauseRx.invalid && (pauseRx.number<run.valid || (pauseRx.number==run.valid && t.at>pauseRx.qualified)) && pauseRx.epoch==stageEpoch)) &&
    run.phase==TxFirst && armedAt>0 && run.limit==adaptive::limit && run.valid &&
    run.attempts==run.valid+1 && run.valid==streamed && pace.count==run.valid &&
    pace.outstanding && pace.reason==adaptive::None &&
    replySeen==run.valid && replyQueued==run.valid && replyDequeued==run.valid &&
    confirmedParts==2*run.valid && issued==confirmedParts+misses+retries()+unsigned(retry)+1 &&
    TWAI0.tx_fr_ctr.val==confirmedParts &&
    recent.state(now)==Recent::Ready && recent.epoch==stageEpoch &&
    t.at>armedAt+entryAt(run.valid).sent[0] && t.at<=now &&
    now-armedAt<run.start+txWindow() &&
    now-armedAt<adaptive::planEnd-1000000 && flags==0x10 &&
    c5::interruptPair(t.pre,t.events,c5::Bus|c5::TxDone,0x480) && (t.capture&255)==0x65 &&
    t.counters==((expectedTec()+8u)<<16) && t.tx==0x8886 && (t.status&(invalidStatus & ~TWAIFD_TXS))==0 &&
    (t.status&TWAIFD_STCNT) &&
    TWAI0.rec_tec.val==t.counters && TWAI0.err_norm_err_fd.val==nominalErrors()+1;
}

// Called only for the driver's negative completion of this outgoing frame.
// A new poll gets a new clock only after the one-second backoff including fresh traffic.
// It starts from the identical fixed header, never from the missing tail.
static __attribute__((noinline,noclone)) bool abandonFirst(int64_t done) {
  portENTER_CRITICAL(&mux);
  auto& g=pauseRx;
  const bool retry=arb.lost && !arb.done;
  bool ok=paused() && g.sent && !g.invalid && !fault && !fastFault &&
    !otherClients && run.phase==TxFirst && g.number==run.valid &&
    done>=g.trace.at && done-armedAt<run.start+txWindow() &&
    acceptedParts==issued && issued==confirmedParts+misses+retries()+unsigned(retry) &&
    TWAI0.tx_fr_ctr.val==confirmedParts && !unexpectedCounts() &&
    replySeen==run.valid && trialRegisters();
  if(ok) {
    g.negative=uint32_t(done-armedAt);
    // done records the callback time. GAPTRACE negative distinguishes
    // abandonment from success. Neither TX nor pair count advances.
    if(retry) arb.done=g.negative;
    run.attempts=run.valid; // indices count paired slots, issued remains monotonic
    run.phase=Gap;
    pace.outstanding=false;
    meter={};
  }
  portEXIT_CRITICAL(&mux);
  return ok;
}

// Entered before normal request scheduling. The original time origin never moves.
// Do not borrow from the next request, renew manual consent, or credit stale frames.
static __attribute__((noinline,noclone)) bool waitForRecovery() {
  portENTER_CRITICAL(&mux);
  const bool waiting=trial.event && !trial.qualified;
  portEXIT_CRITICAL(&mux);
  if(!waiting) return false;
  if(cancelled() || !idleBus() || !powered()) { endRun("RECOVERY BLOCKED"); return true; }
  portENTER_CRITICAL(&mux);
  const int64_t now=esp_timer_get_time();
  const auto state=recent.state(now);
  const auto counts=TWAI0.rec_tec.val;
  bool bad=fault || fastFault || otherClients || replySeen || clockFaults || !rxTime.verified ||
    !trialRegisters() || TWAI0.tx_fr_ctr.val || TWAI0.tx_status.val!=0x8888 ||
    trial.discontinuity || trial.epoch!=recent.epoch || state==Recent::Stale ||
    !r7c_route_ok() || now<trial.event || (adaptiveIdle ? (armedAt ? now-armedAt>=firstLimit : now-joinedAt>=3000000) : now-trial.event>=settleUs) ||
    counts>1 || (trial.zero && counts) || (!trial.zero && now-trial.event>=clearUs);
  // Resetting Recent after counter clearance must not hide a gap to the first
  // qualifying frame. Also reject an already-stale first frame after a poll stall.
  if(trial.zero && (recent.count ? recent.start : now)-trial.zero>=Recent::maxGap) bad=true;
  if(!bad && !counts && !trial.zero && recent.count && recent.start>trial.event &&
     !(TWAI0.status.val&TWAIFD_EFT)) {
    trial.zero=now;
    trial.targets=normalCbb;
    // Begin evidence only after a clean counter snapshot.
    recent.reset(Recent::Gathering);
    trial.epoch=recent.epoch;
  }
  if(!bad && trial.zero && state==Recent::Ready && recent.count && recent.start>trial.zero &&
     normalCbb-trial.targets>=40 && normalLast>trial.zero && now>=normalLast &&
     now-normalLast<50000 && !(TWAI0.status.val&TWAIFD_EFT) && !pending()) {
    trial.qualified=now;
    trial.first=recent.start;
    trial.last=normalLast;
    trial.lastTargets=normalCbb-trial.targets;
    stageEpoch=recent.epoch;
  }
  portEXIT_CRITICAL(&mux);
  if(bad) endRun("RECOVERY FAILED");
  return true;
}

// No request in flight. Keep the old sample's age, acquisition limit,
// hardware error history and original scheduling due time throughout.
static __attribute__((noinline,noclone)) bool waitBetweenReads() {
  portENTER_CRITICAL(&mux);
  const bool waiting=paused();
  portEXIT_CRITICAL(&mux);
  if(!waiting) return false;
  if(cancelled() || !idleBus() || !powered()) { endRun("GAP BLOCKED"); return true; }
  static uint32_t shown=0;
  if(shown!=pauseRx.number) {
    shown=pauseRx.number;
    skipCoolant=false;
    gauges(false);
    footer("CHECKING CAN / PAUSED",amber);
  }
  portENTER_CRITICAL(&mux);
  auto& g=pauseRx;
  const auto now=esp_timer_get_time();
  const auto counters=TWAI0.rec_tec.val;
  bool bad=fault || fastFault || otherClients || clockFaults || !rxTime.verified || !trialRegisters() ||
    !r7c_route_ok() || g.invalid || recent.epoch!=g.epoch || recent.state(now)==Recent::Stale ||
    now<g.at || !run.fresh(elapsed()) || run.phase!=Gap ||
    run.valid!=g.number || replySeen!=g.number || replyQueued!=g.number || replyDequeued!=g.number ||
    TWAI0.tx_fr_ctr.val!=g.tx || confirmedParts!=g.tx || issued!=g.tx+retries() ||
    acceptedParts!=issued || counters>unsigned(g.bus && !g.zero) || (!g.zero && now-g.at>=clearUs);
  if(g.zero && (recent.count?recent.start:now)-g.zero>=Recent::maxGap) bad=true;
  if(!bad && !g.zero && !counters && recent.count && recent.start>g.at &&
     !(TWAI0.status.val&TWAIFD_EFT)) {
    g.zero=now;
    g.base=normalCbb;
    recent.reset(Recent::Gathering);
    g.epoch=recent.epoch;
  }
  if(!bad && g.zero && recent.state(now)==Recent::Ready && recent.start>g.zero &&
     normalCbb-g.base>=40 && normalLast>g.zero && normalLast<=now && now-normalLast<50000 &&
     !(TWAI0.status.val&TWAIFD_EFT) && !pending() && now-armedAt<adaptive::planEnd) {
    g.qualified=now;
    g.first=recent.start;
    g.last=normalLast;
    g.targets=normalCbb-g.base;
    stageEpoch=g.epoch;
  }
  portEXIT_CRITICAL(&mux);
  if(bad) endRun("GAP FAILED");
  return true;
}

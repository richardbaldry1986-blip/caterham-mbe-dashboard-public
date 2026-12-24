// One pause for an abandoned header or an interruption between pairs.
// Hold the original arm and hardware counts. The ISR never submits a poll.
static __attribute__((noinline,noclone)) bool waitBetweenReads() {
  portENTER_CRITICAL(&mux);
  const bool waiting=paused();
  portEXIT_CRITICAL(&mux);
  if(!waiting) return false;
  if(blockedPause()) return true;
  auto& g=pauseRx;
  if(!g.sent && !g.base) {
    g.base=1;
    meter={};
    displaySource.prompt("CHECKING CAN / PAUSED",amber);
    const unsigned at=uint32_t(g.at-armedAt);
    if(Serial.printf("REST n=%u at=%u\n",g.number,at)!=12+digits(g.number)+digits(at)) {
      endRun("USB WRITE");
      return true;
    }
  }
  portENTER_CRITICAL(&mux);
  const auto now=esp_timer_get_time();
  const auto counters=unexpectedCounts();
  const char* bad=fault?"CAN CALLBACK":fastFault?"FAST REPEAT":otherClients?"OTHER TESTER":
    clockFaults || !rxTime.verified || now<g.at?"RX CLOCK":
    !trialRegisters()?"CAN REGISTERS":!r7c_route_ok()?"CAN ROUTE":
    g.invalid?"PAUSE INVALID":now-armedAt>=adaptive::planEnd?"SESSION TIMEOUT":
    run.phase!=Gap || run.valid!=g.number?"PAUSE ORDER":
    replySeen!=g.number || replyQueued!=g.number || replyDequeued!=g.number?"RX TOTAL":
    TWAI0.tx_fr_ctr.val!=g.tx || confirmedParts!=g.tx || issued!=g.tx+misses+retries() ||
    acceptedParts!=issued?"TX TOTAL":
    counters>unsigned(g.bus && (!g.sent || g.extraRx) && !g.zero)?"CAN COUNTERS":nullptr;
  if(!bad && !g.zero && now>g.at && !counters && !(TWAI0.status.val&(TWAIFD_EFT|TWAIFD_TXS))) {
    g.zero=now;
    recent.reset(Recent::Gathering);
    g.epoch=recent.epoch;
  }
  // Two distinct periodic broadcasts after counter clearance, in the
  // current epoch. A break discards evidence instead of ending the run.
  if(!bad && g.zero && now-armedAt>=adaptiveDue && (!g.sent || now-g.at>=1000000) && g.epoch==recent.epoch &&
     g.targets>=2 && g.first>g.zero && g.last-g.first>=5000 &&
     now>=g.last && now-g.last<Recent::maxGap && recent.state(now)!=Recent::Stale &&
     !(TWAI0.status.val&(TWAIFD_EFT|TWAIFD_TXS)) && !pending()) {
    recent.why=Recent::Ready; // state() still checks age and progress on every use
    pace.gap=pace.ackGap=true;
    pace.pauseAt=uint32_t(g.at-armedAt);
    g.qualified=now;
    stageEpoch=g.epoch;
  }
  portEXIT_CRITICAL(&mux);
  // Keep USB supervision alive through longer pauses without asserting
  // fresh data. Only a new device timestamp can extend the operator link.
  if(bad) endRun(bad);
  else if(g.qualified && !powered()) endRun("CHECK 5V");
  else if(!g.qualified && now-g.at>=1500000 && uint32_t(now-armedAt)-g.pulse>=1000000) {
    g.pulse=uint32_t(now-armedAt);
    if(Serial.printf("WAIT n=%u at=%u\n",g.number,g.pulse)!=12+digits(g.number)+digits(g.pulse))
      endRun("USB WRITE");
  }
  return true;
}

// Stream qualified evidence before the next command. No fixed pause archive.
static unsigned exportedGaps=0;
static bool exportGap() {
  const auto& g=pauseRx;
  if(!g.qualified || exportedGaps>gapCount) return true;
  char row[416];
  int n=snprintf(row,sizeof row,"GAP n=%u bus=%u at=%llu clear=%llu first=%llu last=%llu qualified=%llu targets=%u tx=%u errors=%u repeats=%u extraRx=%u\n",
    g.number,unsigned(g.bus),(unsigned long long)g.at,(unsigned long long)g.zero,
    (unsigned long long)g.first,(unsigned long long)g.last,(unsigned long long)g.qualified,
    g.targets,g.tx,nominalErrors(),g.repeats,g.extraRx);
  if(n<=0 || n>=sizeof row) return false;
  if(g.bus) {
    const auto& t=g.trace;
    if(g.sent) n+=snprintf(row+n,sizeof row-n,"GAPTRACE sent=%u negative=%u ",g.sent,g.negative);
    if(n>=sizeof row) return false;
    n+=snprintf(row+n,sizeof row-n,"%sus=%llu hal=%X pre=%X capture=%X counts=%X tx=%X status=%X\n",
      g.sent?"":"GAPTRACE ",(unsigned long long)t.at,t.events,t.pre,t.capture,t.counters,t.tx,t.status);
  }
  if(n<=0 || n>=sizeof row || Serial.write((const uint8_t*)row,n)!=n) return false;
  ++exportedGaps;
  return true;
}


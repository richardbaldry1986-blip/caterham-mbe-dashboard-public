#pragma once
// Included from reader.hpp inside the reader namespace. Off-car commissioning.
// Eligibility for a comparison is independent of permission to send a query.
static int64_t lastOffer=0;
static bool ackRequested=false;
static bool drained=false,stagePrompt=false,stageDrained=false;
static int64_t nextBeat=0;
static bool eligible(int64_t now,uint32_t& epoch) {
  const bool repeatedTarget=baseline.current(now);
  epoch=repeatedTarget?(baseline.epoch|0x80000000u):(recent.epoch&0x7fffffffu);
  return !fault && !otherClients && startup.watching && !startup.closed && now>=readyAt &&
         (repeatedTarget || recent.state(now)==Recent::Ready);
}
static bool comparisonReady(uint32_t& epoch) {
  portENTER_CRITICAL(&mux);
  const bool ok=eligible(esp_timer_get_time(),epoch);
  portEXIT_CRITICAL(&mux);
  return ok;
}
extern "C" __attribute__((noinline,noclone)) unsigned r7b_input(int64_t now) {
  // Drain at startup and after a real gap, not on every noisy READY edge.
  if(!Serial || now<readyAt || !lastOffer || now<lastOffer ||
     now-lastOffer>=ackBudget || otherClients || fault) {
    drained=false;
    command(false);
    return 0;
  }
  if(!drained) {
    if(Serial.available()) command(false);
    else drained=true;
    return 0;
  }
  return command(true);
}
static bool pending() {
  return TWAI0.int_stat.val&(c5::Sources|c5::Rx|c5::State|c5::Warning);
}
extern "C" __attribute__((noinline,noclone)) bool r7b_seal(unsigned limit) {
  if(!idleBus() || !passiveRoute()) return false;
  uint32_t epoch;
  portENTER_CRITICAL(&mux);
  const auto now=esp_timer_get_time();
  // Only seal the current live window. No byte is replayed, and no
  // permission is retained beyond this one bounded comparison.
  const bool ok=limit==21 && ackRequested && now>=ackInputAt && now-ackInputAt<ackBudget &&
                eligible(now,epoch) && !pending();
  if(ok) { startup.closed=true; finishingAllowed=true; }
  portEXIT_CRITICAL(&mux);
  return ok;
}
static __attribute__((noinline,noclone)) void statusRow(bool ready,unsigned state) {
  footer(!Serial?"PASSIVE / USB REQUIRED":ready?"ACK READY / NO READ":state==Recent::Busy?"OTHER CLIENT / HOLD":
         state==Recent::Waiting?"USB READY / PASSIVE":"OBSERVING / NO READ",ready?mint:muted);
  if(Serial) Serial.printf("r8r PASSIVE state=%u ready=%u\n",state,unsigned(ready));
}
// Under mux. Recent resets on a repeat, protocol event or traffic gap.
// Require a complete new window and retain the original counters for review.
static bool recoveredAck(int64_t now) {
  if(!ackStats.fastSame) return true;
  return ackRepeatAt>=ackAt && rxTime.verified &&
    !clockFaults && !fastFault && recent.start>ackRepeatAt &&
    recent.last-recent.start>=Recent::span && recent.last<=now &&
    (!ackStats.events || recent.start>ackStats.last);
}
// No application TX queue or node state survives either boundary.
static bool beginNormal() {
  if(!ackOnly || !idleBus() || cancelled() || !powered()) return false;
  portENTER_CRITICAL(&mux);
  const int64_t now=esp_timer_get_time();
  const bool allow=!fault && !otherClients && ackStats.watching && !ackStats.closed &&
    now>=ackAt && now-ackAt<stageLimit && recent.epoch==stageEpoch &&
    recent.state(now)==Recent::Ready && !pending();
  if(allow) {
    qualifiedAck=ackStats.fastSame==offerFast && recoveredAck(now) && ackStats.events==offerEvents && (!offerEvents ||
      (ackStats.last>=ackAt && now-ackStats.last>=Recent::span && rxTime.verified));
    if(!qualifiedAck) { portEXIT_CRITICAL(&mux); return false; }
    finishingAllowed=true; ackStats.closed=true; ackStats.watching=false; participating=false; }
  portEXIT_CRITICAL(&mux);
  if(!allow || !closeNode() || fault || cancelled()) return false;
  portENTER_CRITICAL(&mux);
  ackOnly=false;
  recent.reset(Recent::Waiting);
  participating=true;
  portEXIT_CRITICAL(&mux);
  if(fault || !openNode(false) || cancelled() || !idleBus()) return false;
  portENTER_CRITICAL(&mux);
  joinedAt=esp_timer_get_time();
  portEXIT_CRITICAL(&mux);
  header("B / CHECK LINK",amber);
  footer("NORMAL / NO REQUEST",amber);
  Serial.printf("r8r STAGE NORMAL us=%llu\n",(unsigned long long)joinedAt);
  return true;
}
#include "wait.hpp"
static __attribute__((noinline,noclone)) void checkStage(int64_t now) {
  if(!Serial) return endRun("USB STOP");
  if(!idleBus()) return endRun("MBE BUSY");
  uint32_t epoch;
  const auto state=snapshot(&epoch);
  if(!ackOnly) {
    // An explicit B profile was accepted. Require new observations after
    // switching to normal, before arming the fixed query.
    if(cancelled()) return endRun("USB STOP");
    if(repeated()) return endRun("FAST REPEAT");
    if(now<joinedAt || now-joinedAt>=3000000) return endRun("NO NORMAL LINK");
    if(state!=Recent::Ready) return;
    if(!powered()) return endRun("CHECK 5V");
    if(waitForRecovery()) return;
    if(!freshLink() || !idleBus()) return endRun("STALE LINK");
    // Seal the window again under the ISR lock. A pending trial cannot arm.
    portENTER_CRITICAL(&mux);
    const int64_t seal=esp_timer_get_time();
    const bool valid=!fault && !fastFault && !otherClients && epoch==recent.epoch &&
      recent.state(seal)==Recent::Ready && (!trial.event || (trial.qualified && trial.epoch==epoch));
    if(valid) { stageEpoch=epoch; armedAt=seal; }
    portEXIT_CRITICAL(&mux);
    if(!valid) { if(!waitForRecovery()) endRun("STALE LINK"); return; }
    step(Arm,0,adaptiveIdle?adaptive::limit:idleRequested?idleLimit:offLimit);
    header(adaptiveIdle?"10 HZ IDLE":idleRequested?"STATIONARY IDLE":"ENGINE OFF",amber);
    footer("WAITING FOR COOLANT",muted);
    Serial.printf("r8r STAGE ARMED us=%llu mode=%s\n",(unsigned long long)armedAt,profileName());
    return;
  }
  if(now<ackAt || now-ackAt>=stageLimit) return endRun("ACK TIMEOUT");
  // Withdraw once per invalidated offer, including a burst before the next poll.
  // Never recycle a partial command, a gap, repeated traffic or a stale key.
  if(stagePrompt && (state!=Recent::Ready || epoch!=stageEpoch)) {
    portENTER_CRITICAL(&mux);
    const bool changedOffer=ackStats.events>offerEvents || ackStats.fastSame>offerFast;
    const auto changed=ackRepeatAt>ackStats.last?ackRepeatAt:ackStats.last;
    const bool wait=withdrawn<39 && !fault && !fastFault && !otherClients && !clockFaults &&
      rxTime.verified && changedOffer && changed>ackAt && recent.epoch!=stageEpoch &&
      now>=changed && now-changed<Recent::maxGap && !TWAI0.rec_tec.val;
    portEXIT_CRITICAL(&mux);
    if(!wait || cancelled()) return endRun("STALE LINK");
    ++withdrawn;
    stagePrompt=stageDrained=false;
    Serial.printf("r8r STAGE WAIT us=%llu\n",(unsigned long long)now);
    footer("WAIT / NO REQUEST",amber);
    return;
  }
  if(now>=nextBeat && Serial.availableForWrite()>=128) {
    nextBeat=now+500000;
    portENTER_CRITICAL(&mux);
    const auto n=ackStats.frames,c=ackStats.cbb,f=ackStats.fastSame,ev=ackStats.events;
    portEXIT_CRITICAL(&mux);
    Serial.printf("r8r LINK us=%llu state=%u rx=%u cbb=%u fast=%u events=%u\n",
      (unsigned long long)now,unsigned(state),n,c,f,ev);
  }
  if(!stagePrompt) {
    if(cancelled()) return endRun("EARLY INPUT");
    if(state!=Recent::Ready) return;
    portENTER_CRITICAL(&mux);
    const bool current=epoch==recent.epoch && recent.state(esp_timer_get_time())==Recent::Ready &&
      !fault && !otherClients && recoveredAck(now) && !TWAI0.rec_tec.val &&
      (!ackStats.events || (rxTime.verified && now>=ackStats.last+Recent::span));
    if(current) {
      offerEvents=ackStats.events;
      offerFast=ackStats.fastSame;
      offerStart=recent.start;
      offerLast=recent.last;
    }
    portEXIT_CRITICAL(&mux);
    if(!current) return;
    stageEpoch=epoch;
    stagePrompt=true;
    footer("B READY / NO REQUEST",amber);
    Serial.printf("r8r STAGE READY us=%llu\n",(unsigned long long)now);
    return;
  }
  if(state!=Recent::Ready || epoch!=stageEpoch) return endRun("STALE LINK");
  if(!stageDrained) {
    if(cancelled()) return endRun("EARLY INPUT");
    stageDrained=true;
    return;
  }
  const unsigned n=command(true);
  if(n) {
    if(offerFast && n!=12 && n!=13) return endRun("READ CANCELLED");
    if(withdrawn ? (n!=13 || commandOffer!=withdrawn+1) : (n!=10 && n!=11 && n!=12)) return endRun("READ CANCELLED");
    idleRequested=n!=10;
    adaptiveIdle=n==12 || n==13;
    if(!beginNormal()) return endRun("READ CANCELLED");
  }
}
static __attribute__((noinline,noclone)) void pollReader() {
  if(locked) {
    if(!Serial) return;
    const bool requested=command(true)==1;
    if(requested || reportPending) { reportPending=false; dump(); }
    return;
  }
  const int64_t now=esp_timer_get_time();
  if(!busHealthy()) return endRun("CAN FAULT");
  if(now>=nextCheck) {
    if(!powered()) return endRun("CHECK 5V");
    nextCheck=now+500000;
  }
  if(!active) {
    if(!idleBus()) return endRun("MBE BUSY");
    uint32_t e;
    const bool ready=comparisonReady(e) && bool(Serial);
    if(ready) lastOffer=esp_timer_get_time();
    if(!ackRequested) {
      const unsigned n=r7b_input(esp_timer_get_time());
      if(n==21) {
        ackRequested=true;
        Serial.printf("r8r ACK_RX us=%llu\n",(unsigned long long)ackInputAt);
      }
    }
    if(ackRequested) {
      if(cancelled() || otherClients || fault) return endRun("ACK CANCELLED");
      if(esp_timer_get_time()-ackInputAt>=ackBudget) return endRun("ACK EXPIRED");
      if(!ready) return;
      if(!powered() || cancelled()) return endRun("ARM FAILED");
      if(!r7b_seal(21)) return;
      ackRequested=false;
    } else {
    const auto raw=snapshot();
    // Hold the same footer across a noisy burst. Details still go to WATCH.
    const auto state=ready?Recent::Ready:raw==Recent::Waiting || raw==Recent::Busy?raw:Recent::Gathering;
    if(ready!=announced || shownEvents!=unsigned(state)) {
      announced=ready;
      shownEvents=unsigned(state);
      statusRow(ready,state);
    }
    return;
    }
    if(!closeNode() || fault ||
       uxQueueMessagesWaiting(incoming) || cancelled()) return endRun("ARM FAILED");
    portENTER_CRITICAL(&mux);
    startup.watching=false;
    recent.reset(Recent::Waiting);
    ackOnly=true;
    ackStats.watching=true;
    participating=true;
    portEXIT_CRITICAL(&mux);
    if(fault || !openNode(false) || cancelled() || !idleBus()) return endRun("ACK SETUP");
    active=true;
    ackAt=esp_timer_get_time();
    nextBeat=ackAt+500000;
    header("r8r ACK ONLY",amber);
    footer("OBSERVE / NO REQUEST",amber);
    Serial.printf("r8r STAGE ACK us=%llu mode=%X\n",(unsigned long long)ackAt,ackMode);
    return;
  }
  if(waitForRecovery() || waitBetweenReads()) return;
  if(run.phase==Idle) return checkStage(now);
  if(!Serial || cancelled()) return endRun("USB STOP");
  if(repeated()) return endRun("FAST REPEAT");
  uint32_t epoch;
  if(snapshot(&epoch)!=Recent::Ready || epoch!=stageEpoch) {
    // An RX interrupt can open a pause after the first wait check.
    // It must never carry us past the link check or into a new send.
    if(waitForRecovery() || waitBetweenReads()) return;
    return endRun("STALE LINK");
  }
  if(now<armedAt || now-armedAt>=run.deadline()) return endRun("SESSION TIMEOUT");
  if(run.valid && !run.fresh(elapsed())) return endRun("STALE SAMPLE");
  // Buffer exactly one validated EXT reply in its immutable history slot.
  // No diagnostic TX until both USB lines have been accepted. Poll normally
  // for cancellation, power, bus state and incoming traffic while waiting.
  static bool draining=false;
  Incoming rx{};
  if(xQueueReceive(incoming,&rx,0)==pdTRUE) {
    ++replyDequeued;
    if(rx.id!=response) return endRun("OTHER TESTER");
    if(run.phase!=Await || rx.at<armedAt) return endRun("EXTRA REPLY");
    auto &e=entryAt(run.attempts-1);
    e.rx=uint32_t(rx.at-armedAt);
    memcpy(e.bytes,rx.data,8);
    step(Reply,e.rx,rx.id,rx.data);
    if(run.phase==Failed) return endRun(run.reason==EngineRunning?"ENGINE RUNNING":
                                     run.reason==NotIdle?"NOT AT IDLE":"INVALID REPLY");
    if(!idleBus() || !run.fresh(elapsed())) return endRun("STALE / EXTRA");
    if(!freshLink()) return endRun("STALE LINK");
    draining=true;
  }
  if(draining) {
    auto& e=entryAt(run.valid-1);
    // One immutable pair can wait through a host pause. No new TX until drained.
    if(adaptiveIdle && elapsed()-e.rx>=400000) return endRun("USB BACKLOG");
    if(Serial.availableForWrite()<(adaptiveIdle?208:96)) {
      if(adaptiveIdle) return;
      return endRun("USB BACKLOG");
    }
    draining=false;
    if(!idleBus() || !freshLink() || cancelled()) return endRun("USB STOP");
    rx.at=armedAt+e.rx;
    const unsigned raw=unsigned(e.bytes[2])+256u*e.bytes[3];
    if(adaptiveIdle) {
      const unsigned hz=pace.hz;
      const auto move=pace.accepted(e.rx);
      if(move==adaptive::Stop && pace.reason!=adaptive::Finished) return endRun("PACE STOP");
      adaptiveDue=pace.due;
      const int written=Serial.printf("r8r SAMPLE n=%u us=%llu coolant=%u rpm=%u mv=%u hz=%u next=%u cost=%u move=%u\n",
        run.valid,(unsigned long long)rx.at,raw,run.rpm,run.mv,hz,pace.hz,e.rx-e.sent[0],unsigned(move));
      const unsigned expected=58+digits(run.valid)+digits(rx.at)+digits(raw)+digits(run.rpm)+
        digits(run.mv)+digits(hz)+digits(pace.hz)+digits(e.rx-e.sent[0])+1;
      if(written!=expected || !emitEntry(run.valid,e)) return endRun("USB WRITE");
      streamed=run.valid;
      portENTER_CRITICAL(&mux);
      gapOpen=pace.reason==adaptive::None;
      portEXIT_CRITICAL(&mux);
      meter.add(e.rx,hz,pace.hz);
    } else {
      gauges(true,run.rpm,run.tenths,run.mv);
      char msg[28];
      snprintf(msg,sizeof msg,"LIVE 2 Hz    %u/%u",run.valid,run.limit);
      footer(msg,mint);
      const int written=Serial.printf("r8r SAMPLE n=%u us=%llu coolant=%u rpm=%u mv=%u\n",run.valid,
        (unsigned long long)rx.at,raw,run.rpm,run.mv);
    }
  }
  // Paint the newest sample only in free time between exchanges. No catch-up.
  if(adaptiveIdle && run.phase==Gap && !uxQueueMessagesWaiting(incoming)) {
    static uint32_t shown=0,paint=0,cool=0;
    const uint32_t t=elapsed();
    const bool last=pace.reason==adaptive::Finished;
    if(shown!=run.valid && (!shown || t-paint>=100000 || last) && t+15000<adaptiveDue) {
      skipCoolant=shown && !last && t-cool<500000;
      if(!skipCoolant) cool=t;
      gauges(true,run.rpm,run.tenths,run.mv);
      skipCoolant=false;
      char msg[28];
      const unsigned rate=meter.tenths(run.stamp);
      const char sign=meter.health(run.stamp,pace.hz,rate);
      char actual[8]="--.-";
      if(rate) snprintf(actual,sizeof actual,"%u.%u",rate/10,rate%10);
      snprintf(msg,sizeof msg,"%s/%uHz %c %02u:%02u #%u",actual,pace.hz,sign,
               t/60000000,t/1000000%60,run.valid);
      if(run.rpm<600 || run.rpm>1800) footer("CHECK IDLE RPM",amber);
      else footer(msg,sign=='-' || sign=='!'?amber:sign=='~'?muted:mint);
      shown=run.valid;
      paint=t;
    }
  }
  // No pending request or split sample here. A partial write is a
  // control failure. Leave that record available for the stop report.
  if(adaptiveIdle && run.phase==Gap && archived>exportedLoss &&
     Serial.availableForWrite()>=128) {
    if(!emitLoss(lossAt(exportedLoss))) return endRun("USB WRITE");
    ++exportedLoss;
  }
  // Use the receive ISR timestamp for validation. Do not advance the clock
  // past a pending reply while draining the queue.
  uint32_t at=elapsed();
  if(uxQueueMessagesWaiting(incoming)) return;
  if(run.phase==Await && at-run.start<responseWindow()) {
    return;
  }
  // Use the actual first-submission time for spacing, including software jitter.
  if(run.phase==Gap && run.attempts && (adaptiveIdle?at<adaptiveDue:at-history[run.attempts-1].sent[0]<500000)) return;
  if(adaptiveIdle && run.phase==Gap && pace.reason==adaptive::Finished) {
    if(!run.valid || run.valid!=pace.count || run.valid!=streamed || run.valid!=run.attempts ||
       at>=run.deadline() || !run.fresh(at) || !idleBus() || !freshLink() || cancelled())
      return endRun("FINAL CHECK");
    run.phase=Complete;
    return endRun(nullptr);
  }
  // Do not start a two-part request without its full reply window. The
  // final quiet gap needs no new request and may still complete normally.
  if((run.phase==Quiet || run.phase==Gap) && run.attempts<run.limit &&
      at>run.deadline()-responseWindow()) return endRun("SESSION TIMEOUT");
  portENTER_CRITICAL(&mux);
  gapOpen=false;
  const bool suspended=paused() || (trial.event && !trial.qualified);
  portEXIT_CRITICAL(&mux);
  if(suspended) return;
  step(Tick,at);
  if(run.phase==Failed) return endRun("TIMEOUT");
  if(run.phase==Complete) return endRun(idleBus() && freshLink()?nullptr:"STALE / EXTRA");
  if(run.phase==TxFirst && (!sendPart(0) || !sendPart(1))) return endRun("TX STOP");
}

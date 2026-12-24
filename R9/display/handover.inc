// One USB profile selection within this manual session. Readiness is a
// separate, expiring observation. No CAN command exists until after NORMAL,
// a new observation window, ARMED and the normal submission checks.
static int64_t waitAt=0;

static bool withdrawReady(int64_t now) {
  if(!stagePrompt || withdrawn>=39 || otherClients || fault || fastFault ||
     clockFaults || !rxTime.verified || (!Serial && !qualifyUsb(false))) return false;
  ++withdrawn;
  stagePrompt=false;
  waitAt=now;
  Serial.printf("r20 STAGE WAIT us=%llu\n",(unsigned long long)now);
  displaySource.prompt("WAIT / NO REQUEST",amber);
  return true;
}

enum class JoinResult { Wait, Joined, Stop };
static JoinResult beginNormal() {
  if(!ackOnly || !idleBus() || cancelled() || !powered()) return JoinResult::Stop;
  portENTER_CRITICAL(&mux);
  const int64_t now=esp_timer_get_time();
  const bool safe=!fault && !fastFault && !otherClients && !clockFaults &&
    ackStats.watching && !ackStats.closed && now>=ackAt && now-ackAt<stageLimit;
  const bool current=safe && stagePrompt && recent.epoch==stageEpoch &&
    recent.state(now)==Recent::Ready && ackStats.fastSame==offerFast &&
    recoveredAck(now) && ackStats.events==offerEvents && !unexpectedCounts() &&
    (!offerEvents || (ackStats.last>=ackAt && now-ackStats.last>=Recent::span && rxTime.verified));
  const bool seal=current && !pending();
  if(seal) {
    qualifiedAck=true;
    finishingAllowed=true;
    ackStats.closed=true;
    ackStats.watching=false;
    participating=false;
  }
  portEXIT_CRITICAL(&mux);
  if(!safe) return JoinResult::Stop;
  if(!seal) {
    // Pending RX gets another scheduler tick. A changed window must be
    // withdrawn even if the event raced the last preflight instruction.
    if(!current && !withdrawReady(now)) return JoinResult::Stop;
    return JoinResult::Wait;
  }
  // After sealing, any uncertainty about the node boundary is terminal.
  if(!closeNode() || fault || cancelled()) return JoinResult::Stop;
  portENTER_CRITICAL(&mux);
  ackOnly=false;
  recent.reset(Recent::Waiting);
  participating=true;
  portEXIT_CRITICAL(&mux);
  if(fault || !openNode(false) || cancelled() || !idleBus()) return JoinResult::Stop;
  portENTER_CRITICAL(&mux);
  joinedAt=esp_timer_get_time();
  portEXIT_CRITICAL(&mux);
  displaySource.title("B / CHECK LINK",amber);
  displaySource.prompt("NORMAL / NO REQUEST",amber);
  Serial.printf("r20 STAGE NORMAL us=%llu\n",(unsigned long long)joinedAt);
  return JoinResult::Joined;
}

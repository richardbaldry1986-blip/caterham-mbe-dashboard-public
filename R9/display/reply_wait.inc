// A receive-only IRQ after two confirmed frames cannot release the poll.
// Keep the exact request, link epoch and response deadline. No ISR sends.
static inline bool holdReply(int64_t now,uint32_t flags) {
  const auto& t=lastError;
  if(!adaptiveIdle || !idleRequested || !active || !participating || !enabled ||
     ackOnly || enablePending || locked || fault || fastFault || otherClients ||
     routeProblem || clockFaults || rejected.kind || !rxTime.verified ||
     run.phase!=Await || run.limit!=adaptive::limit || !pace.outstanding ||
     paused() || (trial.event && !trial.qualified) || (arb.lost && !arb.done) ||
     run.attempts!=run.valid+1 || streamed!=run.valid || pace.count!=run.valid ||
     confirmedParts!=2*run.attempts || issued!=acceptedParts ||
     issued!=confirmedParts+misses+retries() || TWAI0.tx_fr_ctr.val!=confirmedParts ||
     replySeen!=run.valid || replyQueued!=run.valid || replyDequeued!=run.valid ||
     recent.epoch!=stageEpoch || recent.state(now)!=Recent::Ready ||
     t.at<=armedAt+run.confirmed || t.at<=waitErrors.last || t.at>now ||
     now-armedAt>=run.deadline() || now-armedAt>=run.start+responseWindow() ||
     !receiveEvent(t,flags) || t.tx!=0x8884 ||
     TWAI0.err_norm_err_fd.val!=nominalErrors()+1) return false;
  if(!waitErrors.count) {
    waitErrors.first=t;
    waitErrors.firstRead=run.attempts;
  }
  ++waitErrors.count;
  waitErrors.last=t.at;
  waitErrors.lastRead=run.attempts;
  lastReceiveCode=t.capture&255;
  if(!archived && !arb.lost) {
    waitErrors.beforeLoss=t.at;
    waitErrors.code=lastReceiveCode;
  }
  return true;
}

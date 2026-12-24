  // One mount, one synchronous owner. No command exists until READY.
  // C5 IDF 5.5.4 _node_queue_tx claims hw_busy atomically, leaving
  // interrupts enabled for _node_start_trans in this task.
  twaifd_ll_mount_tx_buffer(ctx->dev,frame,idx);
  for(;;) {
    const bool stop=cancelled();
    portENTER_CRITICAL(&mux);
    const auto now=esp_timer_get_time();
    const auto us=now-armedAt;
    const auto status=TWAI0.status.val;
    const bool header=!(confirmedParts&1);
    const char* why=
      stop?"STOP":
      (!grant || !active || !participating || ackOnly || locked || !enabled || !attempted)?"OWNER":
      otherClients?"CLIENT":
      replySeen!=run.valid?"REPLY":
      (fault || fastFault || paused())?"CALLBACK":
      !r7c_route_ok()?"ROUTE":
      (issued!=acceptedParts || confirmedParts+misses+archived+unsigned(retryGrant || arb.done)!=issued)?"COUNT":
      (us<run.start || us>=run.deadline() || us-run.start>=txWindow())?"WINDOW":
      (retryGrant?!retryReady(now):arb.lost && !arb.done)?"LOSS":
      (recent.state(now)!=Recent::Ready || recent.epoch!=stageEpoch)?"LINK":
      (adaptiveIdle && (!run.atIdle() || !pace.outstanding || pace.reason!=adaptive::None ||
        pace.count!=run.valid || run.limit!=adaptive::limit || run.valid>=adaptive::limit ||
        (header && !retryGrant && us>=adaptive::cutoff) || !pace.allowed() ||
        us<adaptiveDue || pace.start!=entryAt(run.valid).sent[0]))?"PACE":
      (pauseRx.at && (!trialRegisters() || pauseRx.invalid || pauseRx.epoch!=stageEpoch))?"PAUSE":
      (trial.event && (!trial.qualified || !trialRegisters() ||
        (!issued && (us>=(adaptiveIdle?firstLimit:1000000) || TWAI0.tx_fr_ctr.val || now-normalLast>=50000))))?"TRIAL":
      unexpectedCounts()?"COUNTERS":
      (status&(invalidStatus|TWAIFD_EFT))?"STATUS":nullptr;
    const uint32_t pending=TWAI0.int_stat.val;
    if(!why && (pending&(c5::Sources|c5::TxDone|c5::TxOk|c5::State|c5::Warning|TWAIFD_OFI_INT_ST))) why="IRQ";
    if(!why && (pending&c5::Rx)) {
      // Never skip an unread client or reply. Let the actual ISR classify
      // it, then recheck cancellation, attribution and the original clock.
      portEXIT_CRITICAL(&mux);
      ++rxDeferrals;
      esp_rom_delay_us(20);
      continue;
    }
    if(why) {
      gateReason=why;
      gateIrq=pending;
      gateStatus=status;
      gateAge=uint32_t(us-run.start);
      gateRetry=retryGrant;
      fault=true;
    } else {
      if(retryGrant) arb.retry=uint32_t(us);
      twaifd_ll_set_tx_cmd(ctx->dev,idx,TWAIFD_LL_TX_CMD_READY);
      issued=issued+1;
    }
    grant=false;
    portEXIT_CRITICAL(&mux);
    return;
  }

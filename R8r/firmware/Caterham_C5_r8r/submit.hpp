// ESP32-C5 / IDF 5.5.4 only. Driver sets hw_busy BEFORE the void HAL.
// Grant one synchronous command. If the driver queues it, an ISR may never
// consume the grant. A failed grant retires the node, never re-enables it.
static volatile bool grant=false;

extern "C" void IRAM_ATTR __wrap_twai_hal_set_tx_buffer_and_transmit(
    twai_hal_context_t *ctx, twai_hal_frame_t *frame,uint8_t idx) {
  if(!grant || xPortInIsrContext() || !ctx || ctx->dev!=&TWAI0 ||
     idx || ctx->enable_listen_only || !frame) {
    fault=true;
    return;
  }
  twaifd_ll_mount_tx_buffer(ctx->dev,frame,idx);
  const bool stop=cancelled();
  portENTER_CRITICAL(&mux);
  const auto now=esp_timer_get_time();
  const auto us=now-armedAt;
  const uint32_t pending=TWAI0.int_stat.val;
  if(stop || !grant || fault || fastFault || otherClients || !active || !participating ||
     ackOnly || locked || paused() || !enabled || !r7c_route_ok() || !attempted ||
     issued!=acceptedParts || confirmedParts+archived+unsigned(retryGrant || arb.done)!=issued || replySeen!=run.valid ||
     (retryGrant && (!retryReady(now) || pending)) ||
     (!retryGrant && arb.lost && !arb.done) ||
     recent.state(now)!=Recent::Ready || recent.epoch!=stageEpoch ||
     us<run.start || us>=run.deadline() || us-run.start>=txWindow() ||
     (adaptiveIdle && (!run.atIdle() || !pace.outstanding || pace.reason!=adaptive::None ||
       pace.count!=run.valid || run.limit!=adaptive::limit || run.valid>=adaptive::limit || us>=adaptive::cutoff || pace.hz!=10 ||
       us<adaptiveDue || pace.start!=entryAt(run.valid).sent[0])) ||
     (pauseRx.at && (!trialRegisters() || pauseRx.invalid || pauseRx.epoch!=stageEpoch)) ||
     (trial.event && (!trial.qualified || !trialRegisters() ||
         (!issued && (us>=(adaptiveIdle?firstLimit:1000000) || TWAI0.tx_fr_ctr.val || now-normalLast>=50000)))) ||
     TWAI0.rec_tec.val || (TWAI0.status.val&(invalidStatus|TWAIFD_EFT)) ||
     (pending&(c5::Sources|c5::Rx|c5::TxDone|c5::TxOk|c5::State|c5::Warning|TWAIFD_OFI_INT_ST))) {
    fault=true;
  } else {
    if(retryGrant) arb.retry=uint32_t(us);
    twaifd_ll_set_tx_cmd(ctx->dev,idx,TWAIFD_LL_TX_CMD_READY);
    issued=issued+1;
  }
  grant=false;
  portEXIT_CRITICAL(&mux);
}

// The public API returning OK alone can mean queued. Require evidence
// of this particular command at the hardware boundary before waiting.
extern "C" __attribute__((noinline,noclone)) esp_err_t r8r_submit(
    twai_node_handle_t n,const twai_frame_t *f,int timeout) {
  if(!requiredTxLink || n!=node || f!=&outgoing || timeout || fault ||
     grant || issued!=acceptedParts) return ESP_ERR_INVALID_STATE;
  grant=true;
  const auto rc=twai_node_transmit(n,f,0);
  grant=false;
  if(issued!=acceptedParts+1) {
    fault=true;
    vetoPart=1+(confirmedParts&1);
    return ESP_ERR_INVALID_STATE;
  }
  if(rc!=ESP_OK) { fault=true; return rc; }
  return ESP_OK;
}

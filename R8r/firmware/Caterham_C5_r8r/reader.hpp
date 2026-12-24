#include "hal/twaifd_ll.h"
#include "freertos/timers.h"
#pragma once
#include "esp_rom_gpio.h"
#include "esp_rom_sys.h"
namespace {
using namespace dash;
constexpr gpio_num_t txPin=GPIO_NUM_6,rxPin=GPIO_NUM_1;
static twai_node_handle_t node=nullptr;
static bool enabled=false,active=false,locked=false,changed=false;
static int64_t armedAt=0,readyAt=0,nextCheck=0;
static Session run{};
struct Entry { uint32_t sent[2],done[2],rx; uint8_t bytes[8]; };
// Keep the first request immutable for ISR attribution. The fixed modes
// still fit in RAM. EXT streams each completed row and reuses the tail.
static Entry history[idleLimit]{};
static inline Entry& entryAt(uint32_t index) {
  return history[index?1+(index-1)%(idleLimit-1):0];
}
static uint32_t streamed=0;
// Serial.printf can return a short positive count on disconnect.
static unsigned digits(uint64_t value) {
  unsigned n=1;
  while(value>=10) { value/=10; ++n; }
  return n;
}
static bool emitEntry(unsigned number,const Entry& e) {
  int n=Serial.printf("%u,%u,%u,%u,%u,%u,%02X%02X%02X%02X%02X%02X%02X%02X\n",
    number,e.sent[0],e.done[0],e.sent[1],e.done[1],e.rx,
    e.bytes[0],e.bytes[1],e.bytes[2],e.bytes[3],e.bytes[4],e.bytes[5],e.bytes[6],e.bytes[7]);
  return n==6+16+1+digits(number)+digits(e.sent[0])+digits(e.done[0])+
            digits(e.sent[1])+digits(e.done[1])+digits(e.rx);
}
static adaptive::Meter meter{};
static bool idleRequested=false;
static adaptive::Pacer pace{};
static_assert(adaptive::limit>idleLimit && adaptive::budget>idleDeadline);
static const char* profileName(){return adaptiveIdle?"EXT":idleRequested?"IDLE":"OFF";}
struct Incoming { int64_t at; uint32_t id; uint8_t data[8]; };
struct Confirmation { int64_t at; bool ok; };
static QueueHandle_t incoming,completed;
static portMUX_TYPE mux=portMUX_INITIALIZER_UNLOCKED;
static volatile bool fault=false;
static Startup startup{},ackStats{};
static Cadence ackCadence{};
static Baseline baseline{};
static bool ackOnly=false;
static int64_t ackAt=0;
static uint32_t ackMode=0;
static constexpr uint32_t modeMask=TWAIFD_ROM|TWAIFD_BMM|TWAIFD_ACF|TWAIFD_STM|TWAIFD_ILBP;
// Compare the burst before and during normal participation. Counts only,
// never inputs to the B decoder. Preserve the first rejected callback.
struct Rejection {
  int64_t us;
  uint32_t kind,irq,capture,counters,flags;
};
static Rejection rejected{};
// Latched at the first rejected normal IRQ. Earlier recovered events keep
// their own records. Never infer a TX failure from an old arbitration trace.
static NormalTrace terminalIrq{};
static uint32_t terminalRead=0,terminalPhase=0,terminalTx=0;
static int64_t passiveReturn=0;
static bool retireFailed=false;
static uint32_t vetoPart=0;
extern "C" void __real_twai_hal_set_tx_buffer_and_transmit(twai_hal_context_t*,twai_hal_frame_t*,uint8_t);
static auto volatile requiredTxLink=&__real_twai_hal_set_tx_buffer_and_transmit;
static volatile uint32_t issued=0;
// Collect only after a verified passive return, while permanently locked.
// The same error latch and first rejection remain in force.
static Cadence postTargets{};
static uint32_t postRx=0,postErrors=0;
static uint32_t normalCbb=0,normalFast=0,normalLo=0,normalHi=0;
static int64_t normalFirst=0,normalLast=0;
static bool participating=false;
static Cadence cadence[3]{};
static bool attempted=false;
static int64_t joinedAt=0,stopAt=0;
static bool reportPending=false;
static Recent recent{};
static uint32_t acceptedParts=0,confirmedParts=0,otherClients=0;
#include "reply_trace.hpp"
static bool fastFault=false;
static constexpr int64_t stageLimit=20000000;
static_assert(offLimit==120 && idleLimit==1200, "Review command and display limits together");
static uint32_t routeProblem=0;
// Check the live controller and GPIO matrix, not just requested configuration.
// The first failing bitmask is kept even when shutdown restores the pins.
extern "C" __attribute__((noinline,noclone)) bool r7c_route_ok() {
  const auto& input=GPIO.func_in_sel_cfg[TWAI0_RX_IDX];
  const auto& output=GPIO.func_out_sel_cfg[6];
  uint32_t bad=0;
  if((TWAI0.mode_settings.val & (modeMask|TWAIFD_ENA)) !=
      (TWAIFD_ENA|(ackOnly?TWAIFD_ROM:0u))) bad|=1;
  if(output.out_sel!=TWAI0_TX_IDX || output.out_inv_sel) bad|=2;
  if(!input.sig_in_sel || input.in_inv_sel || input.in_sel!=rxPin ||
      (GPIO.enable.val&2)) bad|=4;
  if(bad && !routeProblem) routeProblem=bad;
  return !bad;
}
static bool announced=false;
static unsigned shownEvents=~0u;
static __attribute__((noinline,noclone)) bool passiveRoute() {
  const auto& input=GPIO.func_in_sel_cfg[TWAI0_RX_IDX];
  const auto& output=GPIO.func_out_sel_cfg[6];
  constexpr uint32_t mask=TWAIFD_ROM|TWAIFD_BMM|TWAIFD_ACF;
  return (TWAI0.mode_settings.val&(modeMask|TWAIFD_ENA))==(mask|TWAIFD_ENA) &&
    input.sig_in_sel && !input.in_inv_sel && input.in_sel==rxPin &&
    !(GPIO.enable.val&2) && (GPIO.enable.val&64) && (GPIO.out.val&64) &&
    output.out_sel==SIG_GPIO_OUT_IDX && !output.out_inv_sel;
}
// One expected startup callback per enable, never a general fault reset.
static volatile bool enablePending=false;
#include "rx_time.hpp"

static const char *result=nullptr;
static twai_frame_t outgoing{};
static uint8_t payload[8];
static uint32_t stageEpoch=0,offerEvents=0,offerFast=0;
static int64_t ackRepeatAt=0,offerStart=0,offerLast=0;
static unsigned withdrawn=0,commandOffer=0;
static bool qualifiedAck=false;
#include "recovery.hpp"
#include "arbitration.hpp"
bool IRAM_ATTR onError(twai_node_handle_t n,const twai_error_event_data_t *e,void*) {
  const auto sample=pendingIrq;
  pendingIrq={};
  portENTER_CRITICAL_ISR(&mux);
  const int64_t now=esp_timer_get_time();
  if(passiveReturn) ++postErrors;
  Startup& obs=ackOnly?ackStats:startup;
  const bool observing=obs.watching && !obs.closed;
  const bool ok=observing && e && n==node && !enablePending && !fault &&
                obs.note(sample,now) && e->err_flags.val==c5::flags(sample);
  const bool trialStart=!observing && e && n==node && candidate(now,e->err_flags.val);
  if(!observing && e && n==node && arbCandidate(now,e->err_flags.val)) {
    if(arb.lost) { lossAt(archived++)=arb; }
    arb={lastError.at,run.attempts,run.phase-TxFirst,confirmedParts,rxBeforeLoss,0,0};
    portEXIT_CRITICAL_ISR(&mux);
    return false;
  }
  const bool interruptGap=!observing && e && n==node && gapError(now,e->err_flags.val);
  baseline.reset();
  recent.reset(otherClients?Recent::Busy:Recent::Errors);
  if(interruptGap || trialStart) lastReceiveCode=lastError.capture&255;
  if(interruptGap) beginPause(now,true);
  else if(trialStart) {
    if(trial.errors) {
      auto& prev=early[trial.errors-1];
      prev.clear=trial.zero;
      prev.qualified=trial.qualified;
    }
    early[trial.errors]={lastError.at,now,0,0,lastError.capture,lastError.status};
    const auto total=trial.errors+1;
    trial={};
    trial.event=now;
    trial.errors=total;
    trial.priorTx=TWAI0.tx_fr_ctr.val;
    trial.epoch=recent.epoch;
  } else if(!ok) {
    if(!rejected.kind) {
      rejected={now,!e?3u:observing?1u:2u,
        sample.irq,sample.capture&255u,sample.counters,e?e->err_flags.val:0};
      if(e && n==node && !observing && participating && !ackOnly && lastError.events) {
        terminalIrq=lastError;
        terminalRead=run.attempts;
        terminalPhase=run.phase;
        terminalTx=TWAI0.tx_fr_ctr.val;
      }
    }
    fault=true;
  }
  portEXIT_CRITICAL_ISR(&mux);
  return false;
}

bool IRAM_ATTR onTx(twai_node_handle_t handle, const twai_tx_done_event_data_t *event, void *) {
  if(!event || handle!=node || event->done_tx_frame!=&outgoing) return onError(handle,nullptr,nullptr);
  BaseType_t wake = pdFALSE;
  Confirmation success{esp_timer_get_time(),event->is_tx_success};
  if (xQueueSendFromISR(completed, &success, &wake) != pdTRUE) onError(handle, nullptr, nullptr);
  return wake == pdTRUE;
}

bool IRAM_ATTR onRx(twai_node_handle_t handle,const twai_rx_done_event_data_t*,void*) {
  uint8_t bytes[64];
  twai_frame_t packet{};
  packet.buffer=bytes;
  packet.buffer_len=sizeof bytes;
  if(handle!=node || twai_node_receive_from_isr(handle,&packet)!=ESP_OK)
    return onError(handle,nullptr,nullptr);
  const auto& h=packet.header;
  const bool classic=!h.rtr && !h.fdf && h.dlc>0 && h.dlc<=8;
  const bool target=classic && h.ide && h.id==broadcast && h.dlc==8;
  const bool diagnostic=h.id==request || h.id==response;
  // Do not compare uninitialised trailing bytes of short data frames.
  if(classic) for(unsigned i=h.dlc;i<8;i++) bytes[i]=0;
  portENTER_CRITICAL_ISR(&mux);
  int64_t at=esp_timer_get_time();
  const bool passive=startup.watching && !startup.closed;
  const bool joined=participating;
  if(joined && !ackOnly) {
    // Capture callback time before target hardware timestamp adjustment.
    traceRx(at,h.id,h.dlc,unsigned(h.ide)|(unsigned(h.rtr)<<1)|(unsigned(h.fdf)<<2));
  }
  // Recent compares adjacent frames, including different IDs delivered by
  // one FIFO drain. Compare all of them on the same verified clock. The
  // B transaction and the nearby-frame trace still use callback time.
  if((classic && !diagnostic && joined) || (target && finishingAllowed && ackOnly)) {
    if(!rxTime.resolve(h.timestamp,at)) {
      ++clockFaults;
      fault=true;
      portEXIT_CRITICAL_ISR(&mux);
      return false;
    }
    if(target) {
      if(rxTime.verified) ++stampedTargets; else ++callbackTargets;
    }
  }
  // A frame already queued at a simultaneous receive error cannot count
  // towards the new window. Still process every diagnostic and clock fault.
  if(joined && !ackOnly && adaptiveIdle && classic && !diagnostic &&
     (lastError.events&c5::RxEvent) && c5::receiveFault(lastError.pre,lastError.events) &&
     ((trial.event && !trial.qualified && !trial.zero && at<=trial.event) ||
      (paused() && pauseRx.bus && !pauseRx.zero && at<=pauseRx.at))) {
    ++normalRx;
    if(target) { if(rxTime.verified) --stampedTargets; else --callbackTargets; }
    portEXIT_CRITICAL_ISR(&mux);
    return false;
  }
  if(trial.event && !trial.qualified && joined &&
     (!classic || diagnostic || at<=trial.event || (trial.zero && at<=trial.zero)))
    trial.discontinuity=true;
  if(paused() && joined && (!classic || diagnostic || at<=pauseRx.at ||
     (pauseRx.zero && at<=pauseRx.zero))) pauseRx.invalid=true;
  bool burst=false;
  if(passive) {
    const uint32_t old=startup.fastSame;
    startup.frame(at,target,bytes);
    if(target) {
      cadence[0].add(at,bytes);
      baseline.target(at,startup);
    }
    burst=startup.fastSame!=old;
  } else if(joined && ackOnly && ackStats.watching && !ackStats.closed) {
    const auto old=ackStats.fastSame;
    ackStats.frame(at,target,bytes);
    if(target) ackCadence.add(at,bytes);
    burst=ackStats.fastSame!=old;
    if(burst) ackRepeatAt=at;
  } else if(joined && !ackOnly) {
    ++normalRx;
    if(target) {
      // A delayed target may precede the first attempted submission.
      const bool after=attempted && at>=armedAt+history[0].sent[0];
      cadence[after?2:1].add(at,bytes);
      uint32_t a,b;
      __builtin_memcpy(&a,bytes,4); __builtin_memcpy(&b,bytes+4,4);
      if(!normalCbb) normalFirst=at;
      else if(at>=normalLast && at-normalLast<1000 && a==normalLo && b==normalHi) {
        ++normalFast; burst=true;
      }
      normalLast=at; normalLo=a; normalHi=b; ++normalCbb;
    }
  } else if(passiveReturn) {
    ++postRx;
    if(target) postTargets.add(at,bytes);
  } else if(startup.closed && !locked) {
    if(finishOld(target,bytes,at)) ++finishedOld;
    else { ++rejectedOld; fault=true; }
  }
  if(passive || joined) {
    if(diagnostic) {
      if(passive || ackOnly || h.id==request) {
        // A silent gap between two requests is not permission to take over.
        // Keep observing, but require a clean boot without another client.
        if(otherClients!=UINT32_MAX) ++otherClients;
        recent.reset(Recent::Busy);
        if(joined) fault=true;
      }
    } else if(classic && !otherClients) {
      const bool isolate=burst && target && joined && !ackOnly && gapEligible(at) &&
        !TWAI0.rec_tec.val && TWAI0.err_norm_err_fd.val==nominalErrors();
      const bool ok=recent.observe(at,h.id|(h.ide?0x80000000u:0),h.dlc,bytes,burst);
      if(!ok && isolate) beginPause(at,false);
      else if(joined && !ackOnly && !ok) fastFault=true;
    }
  }
  portEXIT_CRITICAL_ISR(&mux);
  if(ackOnly || !joined || !diagnostic || h.id!=response) return false;
  if(!classic || !h.ide || h.dlc!=8) return onError(handle,nullptr,nullptr);
  Incoming event{};
  event.at=at;
  event.id=h.id;
  __builtin_memcpy(event.data,bytes,8);
  BaseType_t wake=pdFALSE;
  if(xQueueSendFromISR(incoming,&event,&wake)!=pdTRUE) return onError(handle,nullptr,nullptr);
  portENTER_CRITICAL_ISR(&mux);
  ++replyQueued;
  portEXIT_CRITICAL_ISR(&mux);
  return wake==pdTRUE;
}

__attribute__((noinline,noclone)) bool busHealthy() {
  // The driver's history and our callback count can straddle one IRQ.
  // Driver history counts every callback. Only receive events advance
  // the hardware nominal-error count. Resample if either arrived mid-read.
  auto normalEvents=[]() -> uint32_t {
    return participating ? nominalErrors()+archived+unsigned(arb.lost!=0) : 0u;
  };
  for(unsigned pass=0;pass<3;pass++) {
    portENTER_CRITICAL(&mux);
    const bool passive=startup.watching;
    const uint32_t before=passive?startup.events:ackOnly?ackStats.events:normalEvents();
    portEXIT_CRITICAL(&mux);
    twai_node_status_t status{};
    twai_node_record_t record{};
    if(!enabled || twai_node_get_info(node,&status,&record)!=ESP_OK) return false;
    portENTER_CRITICAL(&mux);
    const bool normalTrial=participating && !ackOnly && trial.event;
    const bool allowOne=(normalTrial && !trial.zero && !trial.qualified &&
      esp_timer_get_time()-trial.event<clearUs) ||
      (participating && paused() && pauseRx.bus && !pauseRx.zero && esp_timer_get_time()-pauseRx.at<clearUs);
    const bool failed=fault || (participating && pauseRx.at &&
      (pauseRx.invalid || !trialRegisters() || TWAI0.rec_tec.val>unsigned(allowOne))) || (normalTrial && (!trialRegisters() ||
      TWAI0.rec_tec.val>unsigned(allowOne) || trial.discontinuity || !trial.errors || trial.priorTx));
    const uint32_t expected=passive?startup.events:ackOnly?ackStats.events:normalEvents();
    portEXIT_CRITICAL(&mux);
    if(failed || (participating && !r7c_route_ok()) || (passive && !passiveRoute()) || status.state!=TWAI_ERROR_ACTIVE ||
       status.tx_queue_remaining!=1 || status.tx_error_count || status.rx_error_count>unsigned(allowOne)) return false;
    if(before==expected) return record.bus_err_num==expected;
  }
  return false;
}
static bool parkTx() {
  if(gpio_set_level(txPin,1)!=ESP_OK) return false;
  esp_rom_gpio_connect_out_signal(txPin,SIG_GPIO_OUT_IDX,false,false);
  return gpio_set_direction(txPin,GPIO_MODE_OUTPUT)==ESP_OK &&
    GPIO.func_out_sel_cfg[6].out_sel==SIG_GPIO_OUT_IDX &&
    !GPIO.func_out_sel_cfg[6].out_inv_sel && (GPIO.out.val&64);
}
#include "retire.hpp"
static bool IRAM_ATTR stateFault(twai_node_handle_t n,const twai_state_change_event_data_t* e,void*) {
  portENTER_CRITICAL_ISR(&mux);
  // IDF 5.5.4 stores hardware state before unmasking the interrupt.
  // Exempt only the initial healthy notification with no state change.
  bool expected=enablePending && n==node && e && e->new_sta==TWAI_ERROR_ACTIVE &&
                e->old_sta==TWAI_ERROR_ACTIVE;
  enablePending=false;
  if (!expected) fault=true;
  portEXIT_CRITICAL_ISR(&mux);
  return false;
}
extern "C" __attribute__((noinline,noclone)) bool r7a_enable_checked() {
  portENTER_CRITICAL(&mux);
  bool start=node && !enabled && !fault && !enablePending;
  if (start) enablePending=true;
  portEXIT_CRITICAL(&mux);
  if (!start) return false;
  enabled=twai_node_enable(node)==ESP_OK;
  portENTER_CRITICAL(&mux);
  enablePending=false;
  portEXIT_CRITICAL(&mux);
  // Refuse warnings, nonzero counters or any error during startup.
  return busHealthy();
}
// IDF 5.5.4 groups all three bits in listen-only. On the separate ACK
// node retain the HAL's listen-only TX prohibition and ROM hardware block.
// Only modify mode on a new disabled C5 controller. Never change global SDK.
extern "C" __attribute__((noinline,noclone)) bool r7h_restrict() {
  const uint32_t prior=TWAI0.mode_settings.val;
  if(enabled || (prior&(modeMask|TWAIFD_ENA))!=(TWAIFD_ROM|TWAIFD_BMM|TWAIFD_ACF))
    return false;
  TWAI0.mode_settings.val=prior&~(TWAIFD_BMM|TWAIFD_ACF);
  return (TWAI0.mode_settings.val&(modeMask|TWAIFD_ENA))==TWAIFD_ROM;
}
__attribute__((noinline,noclone)) bool openNode(bool listenOnly) {

  twai_onchip_node_config_t cfg{};
  cfg.io_cfg.tx = listenOnly ? GPIO_NUM_NC : txPin;
  cfg.io_cfg.rx = rxPin;
  cfg.io_cfg.quanta_clk_out = GPIO_NUM_NC;
  cfg.io_cfg.bus_off_indicator = GPIO_NUM_NC;
  cfg.bit_timing.bitrate = 500000;
  cfg.flags.enable_listen_only = listenOnly || ackOnly;
  cfg.tx_queue_depth = 1;
  cfg.fail_retry_cnt = 0;
  twai_event_callbacks_t cb{};
  cb.on_rx_done = onRx;
  cb.on_error = onError;
  cb.on_state_change = stateFault;
  if (!listenOnly && !ackOnly) cb.on_tx_done = onTx;
  esp_err_t result = twai_new_node_onchip(&cfg, &node);
  if (result == ESP_OK) {

    result = twai_node_register_event_callbacks(node, &cb, nullptr);
  }
  if (result == ESP_OK) {
    // The C5 driver waits for a controller state change inside enable().
    // Reject a continuously low RX input before entering that wait.

    const int64_t deadline = esp_timer_get_time() + 100000;
    while (!gpio_get_level(rxPin)) {
      if (esp_timer_get_time() >= deadline) {
        closeNode();
        return false;
      }
      delay(1);
    }

  }
  if(result==ESP_OK && !listenOnly) rxTime.begin();
  if (result!=ESP_OK || (ackOnly && !r7h_restrict()) || !r7a_enable_checked()) {
    closeNode();
    return false;
  }
  const uint32_t mode=TWAI0.mode_settings.val;
  const uint32_t mask=TWAIFD_ROM|TWAIFD_BMM|TWAIFD_ACF;
  if(listenOnly) return (mode&mask)==mask && parkTx();
  if(ackOnly) ackMode=mode&(modeMask|TWAIFD_ENA);
  return r7c_route_ok();
}
static uint32_t elapsed() { return uint32_t(esp_timer_get_time()-armedAt); }
static void step(Action a,uint32_t at,uint32_t arg=0,const uint8_t* p=nullptr) {
  r7_step(&run,a,at,arg,p);
}
static Recent::State snapshot(uint32_t* epoch=nullptr) {
  portENTER_CRITICAL(&mux);
  // The last frame can be newer than the time at the top of pollReader().
  const Recent::State state=recent.state(esp_timer_get_time());
  if(epoch) *epoch=recent.epoch;
  portEXIT_CRITICAL(&mux);
  return state;
}
static bool repeated() {
  portENTER_CRITICAL(&mux);
  const bool bad=fastFault;
  portEXIT_CRITICAL(&mux);
  return bad;
}
static __attribute__((noinline,noclone)) void dump() {
  Serial.printf("TIMING r8r old=%u rejected=%u stamp=%u callback=%u faults=%u\n",
    finishedOld,rejectedOld,stampedTargets,callbackTargets,clockFaults);
  Serial.printf("BEGIN r8r route=%u limit=%u attempted=%u\n",routeProblem,run.limit,unsigned(attempted));
  Serial.printf("PROFILE mode=%s\n",profileName());
  Serial.printf("RESTRICT us=%llu mode=%X rx=%u cbb=%u fast=%u changed=%u near10=%u events=%u first=%llu last=%llu\n",
    (unsigned long long)ackAt,ackMode,ackStats.frames,ackStats.cbb,ackStats.fastSame,
    ackCadence.changed,ackCadence.near10,ackStats.events,
    (unsigned long long)ackCadence.first,(unsigned long long)ackCadence.last);
  Serial.printf("OFFER withdrawn=%u events=%u last=%llu qualified=%u\n",
    unsigned(withdrawn),offerEvents,(unsigned long long)ackStats.last,unsigned(qualifiedAck));
  Serial.printf("ACK_WINDOW fast=%u repeat=%llu start=%llu last=%llu\n",
    offerFast,(unsigned long long)ackRepeatAt,(unsigned long long)offerStart,(unsigned long long)offerLast);
  Serial.printf("TRANSFER joined=%llu arm=%llu stop=%llu rx=%u clients=%u submitted=%u confirmed=%u\n",
    (unsigned long long)joinedAt,(unsigned long long)armedAt,(unsigned long long)stopAt,
    normalRx,otherClients,acceptedParts,confirmedParts);
  Serial.printf("BUS bit=%u crc=%u form=%u ack=%u stuff=%u first=%02X last=%02X\n",
    startup.kinds[0],startup.kinds[1],startup.kinds[2],startup.kinds[3],startup.kinds[4],
    startup.firstCode,startup.lastCode);
  for(unsigned i=0;i<3;i++) {
    const auto& t=cadence[i];
    Serial.printf("CAD phase=%u n=%u first=%llu last=%llu min=%u max=%u fastSame=%u changed=%u near10=%u\n",
      i,t.count,(unsigned long long)t.first,(unsigned long long)t.last,t.minUs,t.maxUs,t.fastSame,t.changed,t.near10);
  }
  Serial.printf("STARTUP events=%u first_us=%llu last_us=%llu rx=%u cbb=%u fastSame=%u\n",
      startup.events,(unsigned long long)startup.first,(unsigned long long)startup.last,
      startup.frames,startup.cbb,startup.fastSame);
  Serial.printf("NORMAL cbb=%u fastSame=%u first_us=%llu last_us=%llu\n",
      normalCbb,normalFast,(unsigned long long)normalFirst,(unsigned long long)normalLast);
  // No active TX during dump. Preserve the earlier record on LOG.
  for(unsigned i=0;i<2;i++) {
    const NormalTrace& t=i?firstFailedTx:firstError;
    Serial.printf("TRACE r7jT %s us=%llu hal=%X pre=%X capture=%X counts=%X tx=%X status=%X\n",
      i?"TXFAIL":"ERROR",(unsigned long long)t.at,t.events,t.pre,t.capture,t.counters,t.tx,t.status);
  }
  if(terminalIrq.events) {
    const auto& t=terminalIrq;
    Serial.printf("TERMINAL n=%u phase=%u us=%llu hal=%X pre=%X capture=%X counts=%X tx=%X status=%X sent=%u flags=%X\n",
      terminalRead,terminalPhase,(unsigned long long)t.at,t.events,t.pre,t.capture,t.counters,
      t.tx,t.status,terminalTx,rejected.flags);
  }
  Serial.printf("PASSIVE_RETURN us=%llu\n",(unsigned long long)passiveReturn);
  Serial.printf("DRIVER issued=%u veto=%u retired=%u\n",unsigned(issued),vetoPart,unsigned(!retireFailed && (passiveReturn || !node)));
  if(trial.errors>1) for(unsigned i=0;i<trial.errors;i++) {
    const auto& h=early[i];
    const bool last=i+1==trial.errors;
    Serial.printf("EARLY n=%u irq=%llu event=%llu clear=%llu qualified=%llu capture=%X status=%X\n",
      i+1,(unsigned long long)h.irq,(unsigned long long)h.event,
      (unsigned long long)(last?trial.zero:h.clear),(unsigned long long)(last?trial.qualified:h.qualified),h.capture,h.status);
  }
  Serial.printf("RECOVERY event=%llu clear=%llu qualified=%llu targets=%u first=%llu last=%llu errors=%u priorTx=%u\n",
    (unsigned long long)trial.event,(unsigned long long)trial.zero,
    (unsigned long long)trial.qualified,trial.lastTargets,
    (unsigned long long)trial.first,(unsigned long long)trial.last,trial.errors,trial.priorTx);
  for(unsigned i=exportedLoss;i<archived;i++) emitLoss(lossAt(i));
  unsigned gapErrors=trial.errors;
  for(unsigned j=0;pauseRx.at && j<=gapCount;j++) {
    const auto& g=j==gapCount?pauseRx:priorGap[j];
    gapErrors+=unsigned(g.bus);
    Serial.printf("GAP n=%u bus=%u at=%llu clear=%llu first=%llu last=%llu qualified=%llu targets=%u tx=%u errors=%u\n",
      g.number,unsigned(g.bus),(unsigned long long)g.at,(unsigned long long)g.zero,
      (unsigned long long)g.first,(unsigned long long)g.last,(unsigned long long)g.qualified,
      g.targets,g.tx,gapErrors);
    if(g.bus) {
      const auto& t=g.trace;
      Serial.printf("GAPTRACE us=%llu hal=%X pre=%X capture=%X counts=%X tx=%X status=%X\n",
        (unsigned long long)t.at,t.events,t.pre,t.capture,t.counters,t.tx,t.status);
    }
  }
  if(pauseRx.at) Serial.printf("PAUSES count=%u errors=%u\n",gapCount+1,gapErrors);
  Serial.printf("ARB n=%u part=%u lost=%llu prior_tx=%u retry=%u done=%u\n",
    arb.number,arb.part,(unsigned long long)arb.lost,arb.priorTx,arb.retry,arb.done);
  dumpReplyTrace();
  Serial.printf("r8r %s attempts=%u valid=%u reason=%u peak_us=%u\n",result,run.attempts,run.valid,run.reason,run.peakDelay);
  Serial.println("n,submit0,done0,submit1,done1,rx_us,response_hex");
  for(unsigned i=streamed;i<run.attempts && Serial;i++) {
    const Entry& e=entryAt(i);
    Serial.printf("%u,%u,%u,%u,%u,%u,",i+1,e.sent[0],e.done[0],e.sent[1],e.done[1],e.rx);
    if(e.rx) for(uint8_t b:e.bytes) Serial.printf("%02X",b);
    Serial.println();
  }
  // Snapshot at the end of the report. No delay or extra participation.
  portENTER_CRITICAL(&mux);
  const Rejection failure=rejected;
  const Cadence post=postTargets;
  const uint32_t rx=postRx,errors=postErrors;
  const int64_t at=esp_timer_get_time();
  portEXIT_CRITICAL(&mux);
  Serial.printf("REJECT kind=%u us=%llu irq=%X capture=%02X counters=%X flags=%X\n",
      failure.kind,(unsigned long long)failure.us,failure.irq,failure.capture,failure.counters,failure.flags);
  Serial.printf("POST us=%llu rx=%u cbb=%u fast=%u events=%u first=%llu last=%llu\n",
      (unsigned long long)at,rx,post.count,post.fastSame,errors,
      (unsigned long long)post.first,(unsigned long long)post.last);
  Serial.printf("END r8r rows=%u\n",run.attempts);
}
static __attribute__((noinline,noclone)) void endRun(const char* why) {
  stopAt=esp_timer_get_time();
  portENTER_CRITICAL(&mux);
  if(traceIndex && enabled && participating && !ackOnly) takeCounts(traceEnd);
  traceIndex=0;
  startup.watching=false;
  ackStats.watching=false; ackStats.closed=true;
  participating=false;
  startup.closed=true;
  portEXIT_CRITICAL(&mux);
  locked=true;
  active=false;
  if(why && run.phase!=Failed) step(Abort,run.now);
  bool off=closeNode();
  ackOnly=false;
  // A clean run returns to passive reception. Faults leave CAN stopped.
  bool listening=false;
  if(off && !why && !paused() && !fault && !vetoPart && issued==confirmedParts+retries() && (!arb.lost || arb.done) && !uxQueueMessagesWaiting(completed) && !uxQueueMessagesWaiting(incoming)) {
    listening=openNode(true);
    // Verify the complete route and publish one boundary shared with the
    // ISR. A fault during enable/parking must not count as a clean return.
    portENTER_CRITICAL(&mux);
    listening=listening && !fault && passiveRoute();
    if(listening) passiveReturn=esp_timer_get_time();
    portEXIT_CRITICAL(&mux);
    if(!listening) { closeNode(); off=false; }
  }
  if(!listening && !why) off=false;
  if(!listening && changed && !setRail(false)) off=false;
  result=!off?"UNPLUG USB":routeProblem?"MODE / ROUTE":why?why:"COMPLETE";
  const bool snapshotOK=off && listening && !why && !routeProblem && run.phase==Complete &&
    (adaptiveIdle?(pace.reason==adaptive::Finished && streamed==run.valid):run.valid==run.limit) &&
    run.attempts==run.valid && acceptedParts==2*run.valid+retries() && confirmedParts==2*run.valid;
  gauges(snapshotOK,run.rpm,run.tenths,run.mv);
  header(snapshotOK?"LAST / NOT LIVE":result,off&&!why&&!routeProblem?mint:amber);
  if(!snapshotOK) showSummary(cadence,run.peakDelay,routeProblem,startup.events);
  char msg[28];
  snprintf(msg,sizeof msg,"%u/%u  %s",run.valid,run.attempts,listening?"LISTEN ONLY":"STOPPED");
  footer(msg,snapshotOK?mint:0xfaaa);
  reportPending=!Serial;
  if(!reportPending) dump();
}
static bool idleBus() {
  return busHealthy() && !uxQueueMessagesWaiting(incoming) && !uxQueueMessagesWaiting(completed);
}
enum class BootStage { Done, UsbSettle, RailSettle };
static BootStage bootStage=BootStage::Done;
static int64_t bootDue;
static bool showingArt;
extern "C" __attribute__((noinline,noclone)) void r7c_start_passive() {
  if(!earlyTxOK || (GPIO.enable.val&64) || !(GPIO.out.val&64)) {
    checkingPower();
    locked=true; result="EARLY TX CHECK"; footer(result,amber); return;
  }
  if(!requiredLink || !requiredTxLink) { statusLayout(); return endRun("LINK FAILED"); }
  if(!parkTx() || !txParked() || gpio_set_direction(rxPin,GPIO_MODE_INPUT)!=ESP_OK ||
     gpio_set_pull_mode(rxPin,GPIO_PULLUP_ONLY)!=ESP_OK) {
    statusLayout();
    return endRun("GPIO SETUP");
  }
  // Include PNG decoding in the existing settle time. Leave 50 ms for repaint.
  bootDue=esp_timer_get_time()+1200000;
  bootStage=BootStage::UsbSettle;
  showingArt=!Serial.available() && drawArtwork();
  if(!showingArt) checkingPower();
}
static void checkUsbPower() {
  uint8_t id[2],cfg=0;
  if(!getPM(0,id,2) || id[0]!=0x50 || id[1]!=0x20 || !inputOK() || !getPM(powerReg,&cfg,1))
    return endRun("CHECK USB / PM1");
  priorBoost=unsigned((cfg&boost)!=0);
  if(!txParked()) return endRun("TX BEFORE POWER");
  changed=!(cfg&boost);
  if(changed && !setRail(true)) return endRun("PORT POWER");
  bootDue=esp_timer_get_time()+2000000;
  bootStage=BootStage::RailSettle;
}
static void startListening() {
  if(!powered()) return endRun("CHECK 5V");
  if(!txParked()) return endRun("TX AFTER POWER");
  incoming=xQueueCreate(8,sizeof(Incoming));
  completed=xQueueCreate(1,sizeof(Confirmation));
  if(!incoming || !completed) return endRun("CAN INIT");
  // Observe even the first frame during passive enable. Never lose an
  // already-present diagnostic client between enable and setup returning.
  portENTER_CRITICAL(&mux);
  startup.watching=true;
  portEXIT_CRITICAL(&mux);
  if(!openNode(true) || !passiveRoute()) return endRun("CAN INIT");
  header("r8r LISTEN ONLY",mint);
  footer("USB / MANUAL ARM ONLY",muted);
  readyAt=esp_timer_get_time()+1000000;
}
extern "C" __attribute__((noinline,noclone)) void r8r_boot_tick() {
  const int64_t now=esp_timer_get_time();
  if(showingArt && (now>=bootDue-50000 || Serial.available() || fault)) {
    showingArt=false;
    checkingPower();
  }
  if(now<bootDue) return;
  const BootStage stage=bootStage;
  bootStage=BootStage::Done;  // A failed check must never be retried.
  if(stage==BootStage::UsbSettle) checkUsbPower();
  else if(stage==BootStage::RailSettle) startListening();
}
static void bootReader() {
  Serial.begin(115200);
  if(!panel()) {
    checkingPower();
    locked=true; result="WRONG BOARD"; footer(result,amber); return;
  }
  r7c_start_passive();
}
// The ACK budget starts at the first byte, including any USB fragmentation.
static int64_t ackInputAt=0;
constexpr int64_t ackBudget=250000;
static __attribute__((noinline,noclone)) unsigned command(bool ready) {
  static char buf[24];
  static unsigned used=0;
  static bool reject=false;
  static int64_t first=0;
  if(!ready && used) reject=true;
  for(int i=0;i<48 && Serial.available();++i) {
    int c=Serial.read();
    if(c=='\r' || c=='\n') {
      buf[used]=0;
      unsigned n=0;
      if(!reject && ready && esp_timer_get_time()-first<2000000) {
        if(!strcmp(buf,"READ B 120")) n=10;
        if(!strcmp(buf,"READ B IDLE")) n=11;
        if(!strcmp(buf,"READ B EXT")) n=12;
        if(!strncmp(buf,"READ B EXT ",11)) {
          const char *p=buf+11;
          if(*p>='1' && *p<='9' && (!p[1] || (p[1]>='0' && p[1]<='9' && !p[2]))) {
            commandOffer=unsigned(*p-'0')*(p[1]?10:1)+(p[1]?unsigned(p[1]-'0'):0);
            if(commandOffer>=2 && commandOffer<=40) n=13;
          }
        }
        if(!strcmp(buf,"ACK ONLY")) {
          ackInputAt=first;
          n=21;
        }
        if(!strcmp(buf,"STOP")) n=2;
        if(!strcmp(buf,"LOG")) n=1;
      }
      used=0; reject=false;
      if(n) return n;
    } else {
      if(!used) first=esp_timer_get_time();
      if(!ready || c<32 || c>126 || used>=sizeof(buf)-1) reject=true;
      else buf[used++]=char(c);
    }
  }
  return 0;
}
static bool cancelled() {
  if(!Serial) return true;
  for(int i=0;i<8 && Serial.available();++i) {
    int c=Serial.read();
    if(c!='\r' && c!='\n') return true;
  }
  return Serial.available()>0;
}
static bool freshLink() {
  return snapshot()==Recent::Ready && !repeated() && !fault;
}
#include "submit.hpp"
// Yield to an active receive before handing a frame to the driver. No grant
// is outstanding here. A busy receiver alone is not a failed transmission.
static inline void yieldToRx() {
  if(!adaptiveIdle) return;
  const uint32_t irq=TWAI0.int_stat.val;
  if((irq&~(c5::Rx|c5::RxDone)) || fault || fastFault || otherClients) return;
  if((irq&c5::Rx) || (TWAI0.status.val&TWAIFD_RXS)) esp_rom_delay_us(450);
}
static __attribute__((noinline,noclone)) bool sendPart(unsigned i) {
  if(!run.attempts || run.attempts>run.limit || run.limit>(adaptiveIdle?adaptive::limit:idleLimit) || run.valid+1!=run.attempts ||
     confirmedParts!=2*run.valid+i || acceptedParts!=confirmedParts+retries() || !active || ackOnly || !armedAt || i>1 || run.phase!=TxFirst+i || cancelled()) return false;
  auto &e=entryAt(run.attempts-1);
  if(!i) e={};
  // Keep the original clock and minimum gap even after arbitration loss.
  if(i==1) {
    constexpr uint32_t gapUs=450;
    const uint32_t t=elapsed();
    if(!e.done[0] || t<e.done[0]) return false;
    if(t-e.done[0]<gapUs) esp_rom_delay_us(gapUs-(t-e.done[0]));
    if(elapsed()-e.done[0]<gapUs) return false;
  }
  yieldToRx();
  if(cancelled() || !idleBus()) return false;
  memcpy(payload,query[i],8);
  outgoing={}; outgoing.header.ide=true; outgoing.header.id=request;
  outgoing.header.dlc=8; outgoing.buffer=payload; outgoing.buffer_len=8;
  if(!r7c_route_ok() || !freshLink()) return false;
  if(i==0) {
    portENTER_CRITICAL(&mux);
    lastWindow=traceIndex=run.attempts;
    auto& w=windowFor(traceIndex);
    w.count=0;
    w.begin={};
    takeCounts(w.begin);
    portEXIT_CRITICAL(&mux);
  }
  e.sent[i]=elapsed();
  if(adaptiveIdle && !i && (pace.count!=run.valid || pace.begin(e.sent[0])!=adaptive::Collect)) return false;
  if(e.sent[i]-run.start>=txWindow() || fault || !r7c_route_ok()) return false;
  portENTER_CRITICAL(&mux);
  const bool allow=!fault && !fastFault &&
    (!trial.event || (trial.qualified && trialRegisters() && !TWAI0.rec_tec.val &&
       (attempted || (!TWAI0.tx_fr_ctr.val &&
                      TWAI0.tx_status.val==0x8888 && !(TWAI0.status.val&TWAIFD_EFT))))) &&
    recent.state(esp_timer_get_time())==Recent::Ready;
  if(i==0 && run.valid && (adaptiveIdle?e.sent[0]<adaptiveDue:e.sent[0]-history[run.valid-1].sent[0]<500000)) {
    portEXIT_CRITICAL(&mux);
    return false;
  }
  if(allow) attempted=true;
  portEXIT_CRITICAL(&mux);
  const uint32_t submit=elapsed();
  if(!allow || submit>=run.deadline() || submit-run.start>=txWindow() ||
     r8r_submit(node,&outgoing,0)!=ESP_OK) return false;
  ++acceptedParts;
  Confirmation c{};
  if(xQueueReceive(completed,&c,pdMS_TO_TICKS(40))!=pdTRUE) return false;
  while(!c.ok) {
    // Only a matched negative completion may enter here. Never infer
    // arbitration loss from silence. Wait for the winning frame to finish.
    if(!arb.lost || arb.retry || c.at<arb.lost || c.at-armedAt>=run.start+txWindow() ||
       arb.number!=run.attempts || arb.part!=i || fault || cancelled()) return false;
    esp_rom_delay_us(350);
    // Leave interrupts enabled. A delayed winner or busy FIFO uses the
    // remaining exchange budget. Never submit on a timer alone.
    for(;;) {
      if(cancelled() || fault || fastFault || otherClients ||
         elapsed()-run.start>=txWindow()) return false;
      portENTER_CRITICAL(&mux);
      const bool received=normalRx>arb.priorRx && !TWAI0.int_stat.val;
      portEXIT_CRITICAL(&mux);
      if(received) break;
      esp_rom_delay_us(100);
    }
    yieldToRx();
    if(cancelled() || !powered() || !idleBus() || !freshLink()) return false;
    portENTER_CRITICAL(&mux);
    const bool permit=retryReady(esp_timer_get_time()) && !TWAI0.int_stat.val;
    portEXIT_CRITICAL(&mux);
    if(!permit || cancelled()) return false;
    retryGrant=true;
    const auto rc=r8r_submit(node,&outgoing,0);
    retryGrant=false;
    // Another ALI can already have archived the retry before the
    // driver returns. The submit wrapper has checked the issue count.
    if(rc!=ESP_OK) return false;
    ++acceptedParts;
    const uint32_t age=elapsed()-run.start;
    if(age>=txWindow() || xQueueReceive(completed,&c,pdMS_TO_TICKS((txWindow()-age)/1000))!=pdTRUE ||
       c.at-armedAt>=run.start+txWindow()) return false;
    if(c.ok) {
      if(!arb.retry || c.at<=armedAt+arb.retry || TWAI0.tx_fr_ctr.val!=confirmedParts+1) return false;
      arb.done=uint32_t(c.at-armedAt);
    }
  }
  if(arb.lost && !arb.done) return false;
  e.done[i]=uint32_t(c.at-armedAt);
  ++confirmedParts;
  if(!busHealthy() || repeated() || e.done[i]<e.sent[i]) return false;
  step(Sent,e.done[i],i);
  return run.phase!=Failed;
}
#include "stages.hpp"
}

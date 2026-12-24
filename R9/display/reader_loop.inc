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
static Entry* history=nullptr;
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
static bool fixedRequested=false;
static_assert(adaptive::limit>idleLimit && 900000000>idleDeadline);
static const char* profileName(){return adaptiveIdle?(adaptive::budget==180000000?"TRI":"EXT"):idleRequested?"IDLE":"OFF";}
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
static uint32_t vetoPart=0,rxDeferrals=0;
static const char* gateReason="DRIVER";
static uint32_t gateIrq,gateStatus,gateAge,gateRetry;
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
// Terminal report only, after CAN retirement. Limit the amount handed to
// the USB FIFO at once. Never replay bytes of uncertain delivery.
static bool reportShort=false;
static void reportLine(const char* format,...) {
  if(reportShort) return;
  char line[320];
  va_list args;
  va_start(args,format);
  int n=vsnprintf(line,sizeof line,format,args);
  va_end(args);
  if(n<0 || n>=int(sizeof line)) { reportShort=true; return; }
  for(int pos=0;pos<n;) {
    const int size=n-pos>60?60:n-pos;
    delay(2);
    if(Serial.write((const uint8_t*)line+pos,size)!=size) { reportShort=true; return; }
    pos+=size;
  }
}
#pragma once
// Included inside the reader namespace. Stop-report evidence only. All
// observations freeze before controller teardown. No FIFO read or IRQ clear.
struct RxCounts {
  int64_t at;
  uint32_t hw0,hw1,tx,seen,matched,queued,taken,status,fifo,irq;
};
struct Nearby { uint32_t dt,id,dlc,flags; };
struct RxWindow { RxCounts begin; uint32_t count; Nearby frame[4]; };
// EXT streams full reply bytes and request times. Bound only the surrounding
// traffic detail: request 1 and the last eight windows, in request order.
static constexpr unsigned tailCount=8;
static RxWindow windows[1+tailCount]{};
static unsigned lastWindow=0;
static inline __attribute__((always_inline)) RxWindow& windowFor(unsigned n) {
  return windows[n==1?0:1+(n-2)%tailCount];
}
static RxCounts traceEnd{};
static uint32_t traceIndex=0,replySeen=0,replyQueued=0,replyDequeued=0;
// Task with mux held. Only compare hardware counts on supported, stable
// snapshots with no pending FIFO traffic. A delta cannot identify a frame.
static void takeCounts(RxCounts& c) {
  c.at=esp_timer_get_time();
  c.status=TWAI0.status.val;
  const bool hardware=c.status&TWAIFD_STCNT;
  if(hardware) c.hw0=TWAI0.rx_fr_ctr.val;
  c.seen=normalRx;
  c.matched=replySeen;
  c.queued=replyQueued;
  c.taken=replyDequeued;
  c.fifo=TWAI0.rx_status_rx_settings.val;
  c.irq=TWAI0.int_stat.val;
  if(hardware) {
    c.tx=TWAI0.tx_fr_ctr.val;
    c.hw1=TWAI0.rx_fr_ctr.val;
  }
}
// Inside onRx's existing critical section. Log just ID and metadata for
// the first four frames within 4 ms of starting a request. No payloads.
static inline __attribute__((always_inline)) void traceRx(int64_t at,uint32_t id,uint32_t dlc,uint32_t flags) {
  if(id==response) ++replySeen;
  if(!traceIndex) return;
  RxWindow& w=windowFor(traceIndex);
  const int64_t dt=at-w.begin.at;
  if(dt<0 || dt>4000) return;
  const uint32_t pos=w.count++;
  if(pos<4) w.frame[pos]={uint32_t(dt),id,dlc,flags};
}
static void printCounts(unsigned n,const RxCounts& c) {
  reportLine("RXCOUNT n=%u us=%llu hw0=%u hw1=%u tx=%u seen=%u matched=%u queued=%u taken=%u status=%X fifo=%X irq=%X\n",
    n,(unsigned long long)c.at,c.hw0,c.hw1,c.tx,c.seen,c.matched,c.queued,c.taken,c.status,c.fifo,c.irq);
}
static void dumpReplyTrace() {
  for(unsigned n=1;n<=lastWindow;n++) {
    if(n==2 && lastWindow>1+tailCount) n=lastWindow-tailCount+1;
    const auto& w=windowFor(n);
    printCounts(n,w.begin);
    for(unsigned j=0;j<w.count && j<4;j++) {
      const auto& f=w.frame[j];
      reportLine("NEAR n=%u total=%u dt=%u id=%X dlc=%u flags=%X\n",
        n,w.count,f.dt,f.id,f.dlc,f.flags);
    }
  }
  if(traceEnd.at) printCounts(0,traceEnd);
}

static bool fastFault=false;
static uint32_t duplicateRx=0,duplicateId=0,duplicateUs=0,heldTargets=0;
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
static unsigned withdrawn=0,commandOffer=0,selectedOffer=0;
static bool qualifiedAck=false;
// Included inside reader.hpp. No re-enable or counter reset.
// ISR and task share these fields under the existing mux.
struct Trial {
  int64_t event, zero, qualified, first, last;
  uint32_t errors, priorTx;
  uint32_t epoch, targets, lastTargets;
  bool discontinuity;
};
static Trial trial{};
static uint32_t misses=0, missedAtTx=0, missedTec=0;
// An error-active transmitter gains eight on ACK error. Only confirmed
// successful transmissions pay it down. Never write the hardware counters.
static inline unsigned expectedTec() {
  unsigned successes=confirmedParts-missedAtTx;
  return misses && successes<missedTec ? missedTec-successes : 0;
}
static inline unsigned unexpectedCounts() {
  return TWAI0.rec_tec.val^(expectedTec()<<16);
}
// Preserve each admitted IRQ separately. Only the latest uninterrupted
// window can qualify. Never reset the controller or the request clock.
struct Early { int64_t irq,event,clear,qualified; uint32_t capture,status; };
constexpr unsigned earlyCapacity=32;
static Early early[earlyCapacity]{};
// An isolated interruption in a fully accounted EXT gap. Preserve trial and the
// first error trace. No resets of controller counters or request clocks.
struct GapCheck {
  int64_t at,zero,first,last,qualified;
  uint32_t number,epoch,base,targets,tx;
  bool bus,invalid;
  uint32_t sent,negative,repeats,extraRx,pulse;
  NormalTrace trace;
};
static GapCheck pauseRx{};
static uint32_t gapCount=0, priorBus=0;
static volatile bool gapOpen=false;
static struct {
  NormalTrace first;
  int64_t last,beforeLoss;
  uint32_t count,firstRead,lastRead,code;
} waitErrors{};
static inline unsigned nominalErrors() { return trial.errors+waitErrors.count+priorBus+unsigned(pauseRx.bus)+pauseRx.extraRx; }
static inline bool paused() { return pauseRx.at && !pauseRx.qualified; }
constexpr int64_t admissionUs=200000, clearUs=50000, settleUs=750000;
constexpr uint32_t invalidStatus=TWAIFD_DOR|TWAIFD_TXS|TWAIFD_EWL|
  TWAIFD_PEXS|TWAIFD_RXPE|TWAIFD_TXPE|TWAIFD_TXDPE;

// EXT has one deadline per stage. The first request clock never restarts.
constexpr int64_t firstLimit=3000000;
static inline __attribute__((always_inline)) bool receiveCode(uint32_t capture) {
  const unsigned code=capture&255;
  const unsigned kind=(code>>5)&7;
  return kind==0 || kind==1 || kind==2 || kind==4;
}
static inline __attribute__((always_inline)) bool receiveEvent(const NormalTrace& t,uint32_t flags) {
  return (adaptiveIdle ? c5::receiveFault(t.pre,t.events) :
    (t.events==TWAI_HAL_EVENT_BUS_ERR && t.pre==c5::Bus)) &&
    (adaptiveIdle?receiveCode(t.capture):(t.capture&255)==0x83) &&
    flags==c5::flags({c5::Bus,t.counters,t.capture}) && t.counters==((expectedTec()<<16)|1u) &&
    (t.status&0x1ffff)==(TWAIFD_STCNT|TWAIFD_RXS|TWAIFD_EFT|TWAIFD_TXNF);
}
// A second IRQ needs its own trace, one new hardware count and evidence
// of clearance of the previous event. Never rely on the first IRQ twice.
static inline __attribute__((always_inline)) bool candidate(int64_t now,uint32_t flags) {
  const auto& t=lastError;
  const bool again=trial.event && adaptiveIdle && !trial.discontinuity &&
    t.at>trial.event && (!trial.zero || t.at>trial.zero) &&
    (!trial.qualified || t.at>trial.qualified);
  const bool joining=adaptiveIdle && idleRequested && qualifiedAck && !armedAt &&
    run.phase==Idle && !run.limit && !issued && joinedAt>0 && t.at>=joinedAt &&
    now-joinedAt<3000000;
  const bool armed=(adaptiveIdle?qualifiedAck:!ackStats.events) &&
    run.limit==(adaptiveIdle?adaptive::limit:idleLimit) && run.phase==Quiet &&
    armedAt>0 && t.at>=armedAt && now-armedAt<(adaptiveIdle?firstLimit:admissionUs) &&
    (adaptiveIdle || (recent.state(now)==Recent::Ready && recent.epoch==stageEpoch));
  return active && enabled && participating && !locked && !ackOnly && !enablePending &&
    !fault && !fastFault && !routeProblem && !clockFaults && !otherClients &&
    (!trial.event || again) && trial.errors<earlyCapacity && !rejected.kind && !firstFailedTx.events &&
    idleRequested && (joining || armed) &&
    !attempted && !run.attempts && !run.valid && !acceptedParts && !confirmedParts &&
    !replySeen && !replyQueued && rxTime.verified &&
    now>=t.at && (adaptiveIdle || now-t.at<=100) &&
    receiveEvent(t,flags) && t.tx==0x8888 &&
    TWAI0.tx_fr_ctr.val==0 && TWAI0.err_norm_err_fd.val==trial.errors+1;
}

// Task only, with mux held. Never regard a second interrupt or counter jump as benign.
static inline bool trialRegisters() {
  const auto mask=paused() && pauseRx.sent && !pauseRx.zero
      ? invalidStatus & ~TWAIFD_TXS : invalidStatus;
  return !(TWAI0.status.val&mask) &&
    (TWAI0.status.val&TWAIFD_STCNT) && TWAI0.err_norm_err_fd.val==nominalErrors() &&
    !(TWAI0.int_stat.val&(c5::Sources|c5::State|c5::Warning|TWAIFD_OFI_INT_ST));
}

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
    (run.attempts==arb.number && !arb.part && run.phase==TxFirst &&
     arb.done<entryAt(run.valid).sent[0] && arb.priorTx==confirmedParts) ||
    (run.attempts==arb.number && !arb.part && run.phase==TxSecond));
}
static inline bool gapEligible(int64_t now,bool silent=false) {
  return gapOpen && adaptiveIdle && idleRequested && active && participating && enabled &&
    !ackOnly && !locked && !enablePending && !fault && !fastFault && !routeProblem &&
    !clockFaults && !otherClients && !rejected.kind && rxTime.verified &&
    (!pauseRx.at || (pauseRx.qualified && !pauseRx.invalid &&
      pauseRx.epoch==stageEpoch && run.valid>pauseRx.number && now>pauseRx.qualified)) &&
    (!trial.event || trial.qualified) && (!arb.lost || arb.done) &&
    run.phase==Gap && run.limit==adaptive::limit && run.valid && run.valid==run.attempts &&
    streamed==run.valid && pace.count==run.valid && !pace.outstanding && pace.reason==adaptive::None &&
    now>armedAt+run.stamp && now-armedAt<adaptive::planEnd-1000000 &&
    replySeen==run.valid && replyQueued==run.valid && replyDequeued==run.valid &&
    confirmedParts==2*run.valid && issued==acceptedParts && issued==confirmedParts+misses+retries() &&
    TWAI0.tx_fr_ctr.val==confirmedParts && (silent || (recent.epoch==stageEpoch && recent.state(now)==Recent::Ready));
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
    ++gapCount;
    priorBus+=unsigned(pauseRx.bus)+pauseRx.extraRx;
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
     pauseRx.qualified>=t.at || pauseRx.targets<2)) return false;
  if(trial.event && !(!trial.priorTx && !trial.discontinuity &&
     (pauseRx.at || trial.epoch==stageEpoch) && trial.zero>trial.event && trial.qualified>trial.zero &&
     trial.lastTargets>=2 && trial.qualified<=armedAt+entryAt(0).sent[0] &&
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
    issued==confirmedParts+misses+archived+unsigned(arb.lost!=0)+1 && replySeen==run.valid && replyQueued==run.valid && replyDequeued==run.valid &&
    lossHistory(t) && t.at>armedAt+entryAt(run.valid).sent[run.phase-TxFirst] &&
    now>=t.at && now-armedAt<run.start+txWindow() && (c5::lost(t.pre,t.events) ||
      ((t.pre&c5::Rx) && !(t.pre&~(c5::Rx|c5::RxDone|c5::Arb|c5::TxDone)) &&
       t.events==(TWAI_HAL_EVENT_ARB_LOST|TWAI_HAL_EVENT_TX_BUFF_FREE|c5::RxEvent))) &&
    // The linked C5 HAL retains the last bus-error flags on a pure
    // arbitration IRQ. Accept that precise history only after qualification.
    (!flags || (nominalErrors() && flags==c5::flags({c5::Bus,1,lastReceiveCode}))) && t.counters==(expectedTec()<<16) && t.tx==0x8886 &&
    (t.status&invalidStatus)==0 && (t.status&TWAIFD_STCNT) &&
    !unexpectedCounts() && TWAI0.tx_fr_ctr.val==confirmedParts;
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
    confirmedParts==arb.priorTx && acceptedParts==confirmedParts+misses+archived+1 && issued==acceptedParts &&
    TWAI0.tx_fr_ctr.val==confirmedParts && !unexpectedCounts() && lastError.at==arb.lost && lossHistory(lastError) &&
    (TWAI0.status.val&TWAIFD_STCNT) && !otherClients && !fault && !fastFault &&
    !clockFaults && !routeProblem && !rejected.kind && replySeen==run.valid &&
    replyQueued==run.valid && replyDequeued==run.valid && run.valid==pace.count &&
    (!run.valid || pace.ackGap || run.fresh(uint32_t(now-armedAt)));
}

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
  if(!observing && e && n==node && firstMiss(now,e->err_flags.val)) {
    recent.reset(Recent::Errors);
    lastReceiveCode=lastError.capture&255;
    beginPause(now,true);
    pauseRx.sent=entryAt(run.valid).sent[0];
    missedTec=lastError.counters>>16;
    missedAtTx=confirmedParts;
    ++misses;
    portEXIT_CRITICAL_ISR(&mux);
    return false;
  }
  // Another independently accounted RX error invalidates the evidence,
  // not the pause. A counter jump or a TX event still fails closed.
  if(!observing && e && n==node && paused() && run.phase==Gap &&
     !fault && !otherClients && !pauseRx.invalid && lastError.at>pauseRx.at &&
     lastError.at<=now && TWAI0.tx_fr_ctr.val==pauseRx.tx &&
     TWAI0.err_norm_err_fd.val==nominalErrors()+1 &&
     (lastError.tx==0x8884 || lastError.tx==0x8888 || (pauseRx.sent && lastError.tx==0x8886)) &&
     receiveEvent(lastError,e->err_flags.val)) {
    if(!pauseRx.bus) { pauseRx.bus=true; pauseRx.trace=lastError; }
    else ++pauseRx.extraRx;
    lastReceiveCode=lastError.capture&255;
    pauseRx.targets=0;
    pauseRx.zero=0;
    recent.reset(Recent::Errors);
    portEXIT_CRITICAL_ISR(&mux);
    return false;
  }
  if(!observing && e && n==node && holdReply(now,e->err_flags.val)) {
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
     (lastError.events&c5::RxEvent) && (c5::receiveFault(lastError.pre,lastError.events) || (paused() && pauseRx.sent)) &&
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
        !unexpectedCounts() && TWAI0.err_norm_err_fd.val==nominalErrors();
      const uint32_t key=h.id|(h.ide?0x80000000u:0);
      uint32_t lo,hi;
      __builtin_memcpy(&lo,bytes,4);
      __builtin_memcpy(&hi,bytes+4,4);
      const bool duplicate=recent.count && recent.lastId==key &&
        recent.length==h.dlc && recent.low==lo && recent.high==hi &&
        at>=recent.last && at-recent.last<1000;
      if(joined && !ackOnly && adaptiveIdle && !target && duplicate) {
        ++duplicateRx;
        duplicateId=key;
        duplicateUs=uint32_t(at-recent.last);
      } else if(joined && !ackOnly && adaptiveIdle && target && burst && !issued && !attempted) {
        ++heldTargets;
      } else if(joined && !ackOnly && adaptiveIdle && burst && target &&
                !isolate && !paused() && run.valid && armedAt && !fault) {
        ++heldTargets;
      } else {
      const bool ok=recent.observe(at,key,h.dlc,bytes,burst);
      if(ok && paused() && pauseRx.zero && target && at>pauseRx.zero) {
        auto& g=pauseRx;
        if(g.epoch!=recent.epoch || (g.targets && at-g.last>=Recent::maxGap)) {
          g.targets=0;
          g.epoch=recent.epoch;
        }
        if(!g.targets) g.first=at;
        g.last=at;
        ++g.targets;
        recent.why=Recent::Gathering;
      }
      if(!ok && isolate) { beginPause(at,false); pauseRx.repeats=1; }
      else if(!ok && burst && target && joined && !ackOnly && paused()) {
        ++pauseRx.repeats;
        pauseRx.targets=0;
      }
      else if(joined && !ackOnly && !ok) fastFault=true;
      }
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

static uint32_t usbDips,usbRecovered,usbLongest,usbLastPair,usbLastPhase;
static const char* failureDetail=nullptr;
static bool blocked(const char* why) { failureDetail=why; return false; }
__attribute__((noinline,noclone)) bool busHealthy() {
  failureDetail=nullptr;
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
    if(!enabled || twai_node_get_info(node,&status,&record)!=ESP_OK) return blocked("CAN STATUS");
    portENTER_CRITICAL(&mux);
    const bool normalTrial=participating && !ackOnly && trial.event;
    const bool inReply=participating && run.phase==Await && waitErrors.count &&
      waitErrors.lastRead==run.attempts;
    const bool allowOne=inReply ||(normalTrial && !trial.zero && !trial.qualified &&
      (adaptiveIdle || esp_timer_get_time()-trial.event<clearUs)) ||
      (participating && paused() && pauseRx.bus && (!pauseRx.sent || pauseRx.extraRx) && !pauseRx.zero);
    const bool gap=participating && pauseRx.at;
    const bool checking=normalTrial || gap;
    const bool pendingBus=(TWAI0.int_stat.val&~(c5::Rx|c5::RxDone))==c5::Bus;
    const bool between=run.phase==Await || paused() || (run.phase==Gap && gapOpen);
    const auto tec=participating?expectedTec():0;
    const char* issue=fault?"CAN CALLBACK":
        gap && pauseRx.invalid?"PAUSE INVALID":
        normalTrial && (trial.discontinuity || !trial.errors || trial.priorTx)?"TRIAL HISTORY":
        checking && !trialRegisters()?"CAN REGISTERS":
        checking && unexpectedCounts()>unsigned(allowOne)?"CAN COUNTERS":nullptr;
    const uint32_t expected=passive?startup.events:ackOnly?ackStats.events:normalEvents();
    portEXIT_CRITICAL(&mux);
    if((participating && !r7c_route_ok()) || (passive && !passiveRoute())) return blocked("CAN ROUTE");
    if(status.state!=TWAI_ERROR_ACTIVE) return blocked("CAN STATE");
    if(status.tx_queue_remaining!=1) return blocked("TX QUEUE");
    // A callback can split the driver's snapshot from the hardware read.
    // Re-read inside the existing three passes. No send or counter reset.
    if(before!=expected || (between && pendingBus)) continue;
    if(issue) return blocked(issue);
    if(status.tx_error_count!=tec) return blocked("TX COUNTER");
    if(status.rx_error_count>unsigned(allowOne)) return blocked("RX COUNTER");
    if(record.bus_err_num!=expected) return blocked("CAN HISTORY");
    return true;
  }
  return blocked("CAN UNSETTLED");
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
  reportShort=false;
  reportLine("TIMING r29 old=%u rejected=%u stamp=%u callback=%u faults=%u\n",
    finishedOld,rejectedOld,stampedTargets,callbackTargets,clockFaults);
  reportLine("BEGIN r29 route=%u limit=%u attempted=%u\n",routeProblem,run.limit,unsigned(attempted));
  reportLine("PROFILE mode=%s\n",profileName());
  reportLine("RESTRICT us=%llu mode=%X rx=%u cbb=%u fast=%u changed=%u near10=%u events=%u first=%llu last=%llu\n",
    (unsigned long long)ackAt,ackMode,ackStats.frames,ackStats.cbb,ackStats.fastSame,
    ackCadence.changed,ackCadence.near10,ackStats.events,
    (unsigned long long)ackCadence.first,(unsigned long long)ackCadence.last);
  reportLine("OFFER withdrawn=%u events=%u last=%llu qualified=%u selected=%u\n",
    unsigned(withdrawn),offerEvents,(unsigned long long)ackStats.last,unsigned(qualifiedAck),selectedOffer);
  reportLine("ACK_WINDOW fast=%u repeat=%llu start=%llu last=%llu\n",
    offerFast,(unsigned long long)ackRepeatAt,(unsigned long long)offerStart,(unsigned long long)offerLast);
  reportLine("TRANSFER joined=%llu arm=%llu stop=%llu rx=%u clients=%u submitted=%u confirmed=%u\n",
    (unsigned long long)joinedAt,(unsigned long long)armedAt,(unsigned long long)stopAt,
    normalRx,otherClients,acceptedParts,confirmedParts);
  reportLine("BUS bit=%u crc=%u form=%u ack=%u stuff=%u first=%02X last=%02X\n",
    startup.kinds[0],startup.kinds[1],startup.kinds[2],startup.kinds[3],startup.kinds[4],
    startup.firstCode,startup.lastCode);
  for(unsigned i=0;i<3;i++) {
    const auto& t=cadence[i];
    reportLine("CAD phase=%u n=%u first=%llu last=%llu min=%u max=%u fastSame=%u changed=%u near10=%u\n",
      i,t.count,(unsigned long long)t.first,(unsigned long long)t.last,t.minUs,t.maxUs,t.fastSame,t.changed,t.near10);
  }
  reportLine("STARTUP events=%u first_us=%llu last_us=%llu rx=%u cbb=%u fastSame=%u\n",
      startup.events,(unsigned long long)startup.first,(unsigned long long)startup.last,
      startup.frames,startup.cbb,startup.fastSame);
  reportLine("NORMAL cbb=%u fastSame=%u held=%u background=%u id=%X dt=%u first_us=%llu last_us=%llu\n",
      normalCbb,normalFast,heldTargets,duplicateRx,duplicateId,duplicateUs,(unsigned long long)normalFirst,(unsigned long long)normalLast);
  // No active TX during dump. Preserve the earlier record on LOG.
  for(unsigned i=0;i<2;i++) {
    const NormalTrace& t=i?firstFailedTx:firstError;
    reportLine("TRACE r7jT %s us=%llu hal=%X pre=%X capture=%X counts=%X tx=%X status=%X\n",
      i?"TXFAIL":"ERROR",(unsigned long long)t.at,t.events,t.pre,t.capture,t.counters,t.tx,t.status);
  }
  if(terminalIrq.events) {
    const auto& t=terminalIrq;
    reportLine("TERMINAL n=%u phase=%u us=%llu hal=%X pre=%X capture=%X counts=%X tx=%X status=%X sent=%u flags=%X\n",
      terminalRead,terminalPhase,(unsigned long long)t.at,t.events,t.pre,t.capture,t.counters,
      t.tx,t.status,terminalTx,rejected.flags);
  }
  reportLine("PASSIVE_RETURN us=%llu\n",(unsigned long long)passiveReturn);
  if(supplyIssue)
    reportLine("SUPPLY cause=%s flags=%d cfg=%d vin_mv=%d rail_mv=%d\n",
      supplyIssue,supplyFlags,supplyConfig,supplyInput,supplyOutput);
  if(waitErrors.count) {
    const auto& w=waitErrors;
    const auto& t=w.first;
    reportLine("RXWAIT count=%u n=%u end=%u last=%llu prior=%llu code=%02X us=%llu hal=%X pre=%X capture=%X counts=%X tx=%X status=%X\n",
      w.count,w.firstRead,w.lastRead,(unsigned long long)w.last,(unsigned long long)w.beforeLoss,w.code,
      (unsigned long long)t.at,t.events,t.pre,t.capture,t.counters,t.tx,t.status);
  }
  if(usbDips)
    reportLine("USB_STATUS dips=%u recovered=%u longest_us=%u last_pair=%u phase=%u\n",
      usbDips,usbRecovered,usbLongest,usbLastPair,usbLastPhase);
  if(vetoPart || rxDeferrals)
    reportLine("GATE cause=%s retry=%u irq=%X status=%X age=%u waits=%u\n",
      vetoPart?gateReason:"CLEAR",gateRetry,gateIrq,gateStatus,gateAge,rxDeferrals);
  reportLine("DRIVER issued=%u veto=%u retired=%u\n",unsigned(issued),vetoPart,unsigned(!retireFailed && (passiveReturn || !node)));
  if(trial.errors>1) for(unsigned i=0;i<trial.errors;i++) {
    const auto& h=early[i];
    const bool last=i+1==trial.errors;
    reportLine("EARLY n=%u irq=%llu event=%llu clear=%llu qualified=%llu capture=%X status=%X\n",
      i+1,(unsigned long long)h.irq,(unsigned long long)h.event,
      (unsigned long long)(last?trial.zero:h.clear),(unsigned long long)(last?trial.qualified:h.qualified),h.capture,h.status);
  }
  reportLine("RECOVERY event=%llu clear=%llu qualified=%llu targets=%u first=%llu last=%llu errors=%u priorTx=%u\n",
    (unsigned long long)trial.event,(unsigned long long)trial.zero,
    (unsigned long long)trial.qualified,trial.lastTargets,
    (unsigned long long)trial.first,(unsigned long long)trial.last,trial.errors,trial.priorTx);
  for(unsigned i=exportedLoss;i<archived;i++) emitLoss(lossAt(i));
  if(pauseRx.at) reportLine("PAUSES count=%u errors=%u\n",gapCount+1,nominalErrors()-waitErrors.count);
  reportLine("ARB n=%u part=%u lost=%llu prior_tx=%u retry=%u done=%u\n",
    arb.number,arb.part,(unsigned long long)arb.lost,arb.priorTx,arb.retry,arb.done);
  dumpReplyTrace();
  reportLine("r29 %s attempts=%u valid=%u reason=%u peak_us=%u\n",result,run.attempts,run.valid,run.reason,run.peakDelay);
  if(!reportShort) { delay(2); if(Serial.println("n,submit0,done0,submit1,done1,rx_us,response_hex")!=50) reportShort=true; }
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
  reportLine("REJECT kind=%u us=%llu irq=%X capture=%02X counters=%X flags=%X\n",
      failure.kind,(unsigned long long)failure.us,failure.irq,failure.capture,failure.counters,failure.flags);
  reportLine("POST us=%llu rx=%u cbb=%u fast=%u events=%u first=%llu last=%llu\n",
      (unsigned long long)at,rx,post.count,post.fastSame,errors,
      (unsigned long long)post.first,(unsigned long long)post.last);

  if(displayRunning && !reportShort) {
    const auto lcdStats=displayTask.stats();
    reportLine("LCD fb=%u bursts=%u px=%llu push_us=%llu max_push_us=%u max_drive_us=%u max_draw_us=%u stack=%u psram=%u heap=%u\n",
      unsigned(displayTask.drivingAvailable()),lcdStats.bursts,(unsigned long long)lcdStats.pixels,
      (unsigned long long)lcdStats.pushUs,lcdStats.peakBurstUs,lcdStats.drivingPeakUs,lcdStats.peakDrawUs,
      displayTask.freeStack(),unsigned(ESP.getFreePsram()),unsigned(ESP.getFreeHeap()));
  }
  reportLine("END r29 rows=%u\n",run.attempts);
}
static __attribute__((noinline,noclone)) void endRun(const char* why) {
  stopAt=esp_timer_get_time();
  if(why && failureDetail) why=failureDetail;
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
  if(displayRunning) displaySource.stop(why);
  bool off=closeNode();
  ackOnly=false;
  // A clean run returns to passive reception. Faults leave CAN stopped.
  bool listening=false;
  if(off && !why && !paused() && !fault && !vetoPart && issued==confirmedParts+misses+retries() && (!arb.lost || arb.done) && !uxQueueMessagesWaiting(completed) && !uxQueueMessagesWaiting(incoming)) {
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
    run.attempts==run.valid && acceptedParts==2*run.valid+misses+retries() && confirmedParts==2*run.valid;
  char msg[28];
  snprintf(msg,sizeof msg,"%u/%u  %s",run.valid,run.attempts,listening?"LISTEN ONLY":"STOPPED");
  if(displayRunning) displaySource.finish(snapshotOK && !(pace.why&128),result,msg,run,cadence,routeProblem,startup.events);
  else {
    gauges(false);
    header(result,amber);
    showSummary(cadence,run.peakDelay,routeProblem,startup.events);
    footer(msg,amber);
  }
  reportPending=!Serial;
  if(!reportPending) dump();
  if(snapshotOK && !reportPending && !reportShort && !(pace.why&128))offerSave();
}
static bool idleBus() {
  if(!busHealthy()) return false;
  if(uxQueueMessagesWaiting(incoming)) return blocked("EXTRA REPLY");
  if(uxQueueMessagesWaiting(completed)) return blocked("EXTRA TX DONE");
  return true;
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

  static constexpr char passiveTitle[]="r29 LISTEN ONLY";
  header(passiveTitle,mint);
  footer("USB / MANUAL ARM ONLY",muted);
  displayRunning=r9_start_display(passiveTitle);
  if(!displayRunning) {
    // Without the LCD worker no active fault or OFF cue could be shown.
    locked=true;
    result="LCD TASK FAULT";
    footer(result,amber);
    return;
  }
  startReceiver();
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
static bool restoreSupply(){return !changed || setRail(false); }
static void bootReader() {
  Serial.begin(115200);
  if(!panel()) {
    checkingPower();
    locked=true; result="WRONG BOARD"; footer(result,amber); return;
  }
  history=static_cast<Entry*>(heap_caps_calloc(idleLimit,sizeof(Entry),MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT));
  if(!history){locked=true;result="READER MEMORY";footer(result,amber);return;}
  r7c_start_passive();
}
// The ACK budget starts at the first byte, including any USB fragmentation.
static int64_t ackInputAt=0;
constexpr int64_t ackBudget=250000,ackSealBudget=1000000;
static __attribute__((noinline,noclone)) unsigned command(bool ready) {
  static char buf[24];
  static unsigned used=0;
  static bool reject=false;
  static int64_t first=0;
  static unsigned inputWindow=0;
  if(used && inputWindow!=withdrawn) reject=true;
  if(!ready && used) reject=true;
  for(int i=0;i<48 && Serial.available();++i) {
    int c=Serial.read();
    if(c=='\r' || c=='\n') {
      buf[used]=0;
      unsigned n=0;
      if(!reject && ready && esp_timer_get_time()-first<2000000) {
        if(!strcmp(buf,"READ B 120")) n=10;
        if(!strcmp(buf,"READ B IDLE")) n=11;
        if(!strncmp(buf,"READ B TRI",10) && (!buf[10] || buf[10]==' ')) {
          adaptive::threeMinutes();
          memcpy(buf+7,"EXT",3);
        }
        if(!strncmp(buf,"READ B FIX",10) && (!buf[10] || buf[10]==' ')) {
          fixedRequested=true;
          memcpy(buf+7,"EXT",3);
        } else fixedRequested=false;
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
      if(!used) { first=esp_timer_get_time(); inputWindow=withdrawn; }
      if(!ready || c<32 || c>126 || used>=sizeof(buf)-1) reject=true;
      else buf[used++]=char(c);
    }
  }
  return 0;
}
// CDC is advisory until qualified. Only the foreground checks this.
// No flush, reconnect, command replay or clock restart. CAN and USB ISRs
// remain enabled. The HAL calls cancelled() outside its issue lock.
static bool stopInput() {
  for(int i=0;i<8 && Serial.available();++i) {
    const int c=Serial.read();
    if(c!='\r' && c!='\n') return true;
  }
  return Serial.available()>0;
}
static __attribute__((noinline,noclone)) bool qualifyUsb(bool watchStop) {
  // HWCDC clears connected on a single false SOF watchdog reading.
  // Later queries enable IN_EMPTY for a fresh host transaction.
  const int64_t start=esp_timer_get_time();
  int64_t good=0;
  ++usbDips;
  usbLastPair=run.valid;
  usbLastPhase=run.phase;
  for(;;) {
    if(watchStop && stopInput()) return blocked("USB STOP");
    const bool link=bool(Serial);
    const int64_t now=esp_timer_get_time();
    const auto age=now-start;
    if(age>usbLongest) usbLongest=uint32_t(age);
    if(age<0 || age>=20000) return blocked("USB LOST");
    if(!link) good=0;
    else if(!good) good=now;
    else if(now-good>=1000) {
      ++usbRecovered;
      return true;
    }
    esp_rom_delay_us(200);
  }
}
static bool cancelled() {
  if(!Serial && !qualifyUsb(true)) return true;
  return stopInput();
}
static bool freshLink() {
  return snapshot()==Recent::Ready && !repeated() && !fault;
}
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

static __attribute__((noinline,noclone)) bool sendPart(unsigned i) {
  if(!run.attempts || run.attempts>run.limit || run.limit>(adaptiveIdle?adaptive::limit:idleLimit) || run.valid+1!=run.attempts ||
     confirmedParts!=2*run.valid+i || acceptedParts!=confirmedParts+misses+retries() || !active || ackOnly || !armedAt || i>1 || run.phase!=TxFirst+i || cancelled()) return false;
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
    (!trial.event || (trial.qualified && trialRegisters() && !unexpectedCounts() &&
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
  if(!i && !c.ok && paused()) {
    if(!abandonFirst(c.at)) fault=true;
    return false;
  }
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
      const bool received=normalRx>arb.priorRx;
      portEXIT_CRITICAL(&mux);
      if(received) break;
      esp_rom_delay_us(100);
    }
    if(cancelled() || !powered() || !idleBus() || !freshLink()) return false;
    portENTER_CRITICAL(&mux);
    const bool permit=retryReady(esp_timer_get_time());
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
    if(xQueueReceive(completed,&c,age>=txWindow()?0:1+pdMS_TO_TICKS((txWindow()-age)/1000))!=pdTRUE ||
       c.at-armedAt>=run.start+txWindow()) return false;
    if(!i && !c.ok && paused()) {
      if(!abandonFirst(c.at)) fault=true;
      return false;
    }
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
#pragma once
// Included from reader.hpp inside the reader namespace. Off-car commissioning.
// Eligibility for a comparison is independent of permission to send a query.
static int64_t lastOffer=0;
static bool ackRequested=false;
static bool drained=false,stagePrompt=false;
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
  const bool ok=limit==21 && ackRequested && now>=ackInputAt && now-ackInputAt<ackSealBudget &&
                eligible(now,epoch) && !pending();
  if(ok) { startup.closed=true; finishingAllowed=true; }
  portEXIT_CRITICAL(&mux);
  return ok;
}
static __attribute__((noinline,noclone)) void statusRow(bool ready,unsigned state) {
  displaySource.prompt(!Serial?"PASSIVE / USB REQUIRED":ready?"ACK READY / NO READ":state==Recent::Busy?"OTHER CLIENT / HOLD":
         state==Recent::Waiting?"USB READY / PASSIVE":"OBSERVING / NO READ",ready?mint:muted);
  if(Serial) Serial.printf("r29 PASSIVE state=%u ready=%u\n",state,unsigned(ready));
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
  Serial.printf("r29 STAGE WAIT us=%llu\n",(unsigned long long)now);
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
  Serial.printf("r29 STAGE NORMAL us=%llu\n",(unsigned long long)joinedAt);
  return JoinResult::Joined;
}

// Entered before normal request scheduling. The original time origin never moves.
// Do not borrow from the next request, renew manual consent, or credit stale frames.
static bool blockedPause() {
  if(cancelled()) endRun("USB STOP");
  else if(uxQueueMessagesWaiting(incoming)) endRun("EXTRA REPLY");
  else if(uxQueueMessagesWaiting(completed)) endRun("EXTRA TX DONE");
  else return false;
  return true;
}
static __attribute__((noinline,noclone)) bool waitForRecovery() {
  portENTER_CRITICAL(&mux);
  const bool waiting=trial.event && !trial.qualified;
  portEXIT_CRITICAL(&mux);
  if(!waiting) return false;
  if(blockedPause()) return true;
  portENTER_CRITICAL(&mux);
  const int64_t now=esp_timer_get_time();
  const auto state=recent.state(now);
  const auto counts=TWAI0.rec_tec.val;
  bool bad=fault || fastFault || otherClients || replySeen || clockFaults || !rxTime.verified ||
    !trialRegisters() || TWAI0.tx_fr_ctr.val || TWAI0.tx_status.val!=0x8888 ||
    trial.discontinuity || (!adaptiveIdle && (trial.epoch!=recent.epoch || state==Recent::Stale)) ||
    !r7c_route_ok() || now<trial.event || (adaptiveIdle ? (armedAt ? now-armedAt>=firstLimit : now-joinedAt>=3000000) : now-trial.event>=settleUs) ||
    counts>1 || (trial.zero && counts) || (!adaptiveIdle && !trial.zero && now-trial.event>=clearUs);
  // Resetting Recent after counter clearance must not hide a gap to the first
  // qualifying frame. Also reject an already-stale first frame after a poll stall.
  if(trial.zero && (trial.epoch!=recent.epoch || state==Recent::Stale ||
      (recent.count ? recent.start : now)-trial.zero>=Recent::maxGap)) {
    if(!adaptiveIdle) bad=true;
    else { trial.zero=0; trial.targets=0; }
  }
  if(!bad && !counts && !trial.zero && recent.count && recent.start>trial.event &&
     !(TWAI0.status.val&TWAIFD_EFT)) {
    trial.zero=now;
    trial.targets=normalCbb;
    // Begin evidence only after a clean counter snapshot.
    recent.reset(Recent::Gathering);
    trial.epoch=recent.epoch;
  }
  if(!bad && trial.zero && state==Recent::Ready && recent.count && recent.start>trial.zero &&
     normalCbb-trial.targets>=(adaptiveIdle?2:40) && normalLast>trial.zero && now>=normalLast &&
     now-normalLast<50000 && !(TWAI0.status.val&TWAIFD_EFT) && !pending()) {
    trial.qualified=now;
    trial.first=recent.start;
    trial.last=normalLast;
    trial.lastTargets=normalCbb-trial.targets;
    stageEpoch=recent.epoch;
  }
  portEXIT_CRITICAL(&mux);
  if(bad) endRun("RECOVERY FAILED");
  else if(trial.qualified && !powered()) endRun("CHECK 5V");
  return true;
}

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
    g.targets,g.tx,nominalErrors()-waitErrors.count,g.repeats,g.extraRx);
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


static __attribute__((noinline,noclone)) void checkStage(int64_t now) {
  if(!Serial) {
    if(!qualifyUsb(!stagePrompt || selectedOffer)) return endRun("USB STOP");
    now=esp_timer_get_time();
  }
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
    if(!idleBus()) return endRun("MBE BUSY");
    if(!freshLink()) return;
    // Seal the window again under the ISR lock. A pending trial cannot arm.
    portENTER_CRITICAL(&mux);
    const int64_t seal=esp_timer_get_time();
    const bool valid=!fault && !fastFault && !otherClients && epoch==recent.epoch &&
      recent.state(seal)==Recent::Ready && (!trial.event || (trial.qualified && trial.epoch==epoch));
    if(valid) { stageEpoch=epoch; armedAt=seal; }
    portEXIT_CRITICAL(&mux);
    if(!valid) return;
    step(Arm,0,adaptiveIdle?adaptive::limit:idleRequested?idleLimit:offLimit);
    displaySource.title(adaptiveIdle?"10 HZ IDLE":idleRequested?"STATIONARY IDLE":"ENGINE OFF",amber);
    displaySource.prompt("WAITING FOR COOLANT",muted);
    Serial.printf("r29 STAGE ARMED us=%llu mode=%s\n",(unsigned long long)armedAt,profileName());
    return;
  }
  if(now<ackAt || now-ackAt>=stageLimit) return endRun("ACK TIMEOUT");
  // Keep the original ACK deadline. Consume a complete profile exactly
  // once even when the USB bytes cross a withdrawal in the opposite direction.
  if(!stagePrompt && !withdrawn) {
    if(cancelled()) return endRun("EARLY INPUT");
  } else if(selectedOffer) {
    if(cancelled()) return endRun("USB STOP");
  } else {
    const unsigned n=command(true);
    if(n) {
      const unsigned offer=n==13?commandOffer:1;
      const unsigned latest=withdrawn+unsigned(stagePrompt);
      if(n<10 || n>13 || !offer || offer!=latest ||
         ((withdrawn || offerFast) && n<12)) return endRun("READ CANCELLED");
      selectedOffer=offer;
      idleRequested=n!=10;
      adaptiveIdle=n==12 || n==13;
      pace.fixed=fixedRequested;
    }
  }
  if(stagePrompt && (state!=Recent::Ready || epoch!=stageEpoch)) {
    if(!withdrawReady(now)) return endRun("STALE LINK");
    return;
  }
  if(now>=nextBeat && Serial.availableForWrite()>=128) {
    nextBeat=now+500000;
    portENTER_CRITICAL(&mux);
    const auto n=ackStats.frames,c=ackStats.cbb,f=ackStats.fastSame,ev=ackStats.events;
    portEXIT_CRITICAL(&mux);
    Serial.printf("r29 LINK us=%llu state=%u rx=%u cbb=%u fast=%u events=%u\n",
      (unsigned long long)now,unsigned(state),n,c,f,ev);
  }
  if(!stagePrompt) {
    if(state!=Recent::Ready || (waitAt && now-waitAt<Recent::span)) return;
    portENTER_CRITICAL(&mux);
    const bool current=epoch==recent.epoch && recent.state(esp_timer_get_time())==Recent::Ready &&
      !fault && !otherClients && recoveredAck(now) && !unexpectedCounts() &&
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
    displaySource.prompt("B READY / NO REQUEST",amber);
    Serial.printf("r29 STAGE READY us=%llu\n",(unsigned long long)now);
    return;
  }
  if(selectedOffer && beginNormal()==JoinResult::Stop) return endRun("READ CANCELLED");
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
        Serial.printf("r29 ACK_RX us=%llu\n",(unsigned long long)ackInputAt);
      }
    }
    if(ackRequested) {
      if(cancelled() || otherClients || fault) return endRun("ACK CANCELLED");
      if(esp_timer_get_time()-ackInputAt>=ackSealBudget) return endRun("ACK EXPIRED");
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
    displaySource.title("R29 ACK ONLY",amber);
    displaySource.prompt("OBSERVE / NO REQUEST",amber);
    Serial.printf("r29 STAGE ACK us=%llu mode=%X\n",(unsigned long long)ackAt,ackMode);
    return;
  }
  if(waitForRecovery() || waitBetweenReads()) return;
  if(run.phase==Idle) return checkStage(now);
  if(pauseRx.qualified && exportedGaps<=gapCount && !exportGap()) return endRun("USB WRITE");
  if(cancelled()) return endRun("USB STOP");
  if(repeated()) return endRun("FAST REPEAT");
  uint32_t epoch;
  if(snapshot(&epoch)!=Recent::Ready || epoch!=stageEpoch) {
    // Loss of periodic traffic between fully paired reads. Never
      // extend an outstanding request or join a new diagnostic session.
      portENTER_CRITICAL(&mux);
      const auto loss=esp_timer_get_time();
      if(adaptiveIdle && run.phase==Quiet && !attempted && !issued && armedAt &&
         loss>=armedAt && loss-armedAt<firstLimit && !fault && !otherClients && !fastFault) {
        if(recent.state(loss)==Recent::Ready && !unexpectedCounts() && trialRegisters() && !pending()) {
          stageEpoch=recent.epoch;
          if(trial.qualified) trial.epoch=stageEpoch;
        }
        portEXIT_CRITICAL(&mux);
        return;
      }
      if(recent.state(loss)==Recent::Stale && gapEligible(loss,true) &&
         !unexpectedCounts() && trialRegisters()) {
        recent.reset(Recent::Stale);
        beginPause(loss,false);
      }
      portEXIT_CRITICAL(&mux);
    // It must never carry us past the link check or into a new send.
    if(waitForRecovery() || waitBetweenReads()) return;
    return endRun("STALE LINK");
  }
  if(now<armedAt || now-armedAt>=run.deadline()) return endRun("SESSION TIMEOUT");
  static bool waitingLate=false;
  const bool awaiting=adaptiveIdle && run.phase==Await;
  if(awaiting && !waitingLate && elapsed()-pace.start>=adaptive::liveLimit) {
    waitingLate=true;
    meter={};
    displaySource.prompt("WAITING FOR REPLY",amber);
  }
  if(!adaptiveIdle && run.valid && !run.fresh(elapsed())) return endRun("STALE SAMPLE");
  // Buffer exactly one validated EXT reply in its immutable history slot.
  // No diagnostic TX until both USB lines have been accepted. Poll normally
  // for cancellation, power, bus state and incoming traffic while waiting.
  static bool draining=false;
  Incoming rx{};
  if(awaiting && waitErrors.lastRead==run.attempts &&
     (unexpectedCounts() || (TWAI0.status.val&TWAIFD_EFT))) {
    if(elapsed()-run.start>=responseWindow()) return endRun("RX UNSETTLED");
    return;
  }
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
    if(!idleBus() || (!adaptiveIdle && !run.fresh(elapsed()))) return endRun("STALE / EXTRA");
    if(!freshLink()) return endRun("STALE LINK");
    draining=true;
  }
  if(draining) {
    auto& e=entryAt(run.valid-1);
    // One immutable pair can wait through a host pause. No new TX until drained.
    // While USB drains the link, power and cancellation checks continue.
    // Keep one immutable pair and send nothing else until it has been logged.
    if(Serial.availableForWrite()<(adaptiveIdle?208:96)) {
      if(adaptiveIdle) return;
      return endRun("USB BACKLOG");
    }
    draining=false;
    if(!idleBus()) return endRun("CAN FAULT");
    if(!freshLink()) return endRun("STALE LINK");
    if(cancelled()) return endRun("USB STOP");
    rx.at=armedAt+e.rx;
    const unsigned raw=unsigned(e.bytes[2])+256u*e.bytes[3];
    if(adaptiveIdle) {
      const unsigned hz=pace.hz;
      pace.totalLosses=retries();
      pace.lag=elapsed()-e.rx;
      const auto move=pace.accepted(e.rx);
      if(move==adaptive::Stop && pace.reason!=adaptive::Finished) return endRun("PACE STOP");
      adaptiveDue=pace.due;
      const int written=Serial.printf("r29 SAMPLE n=%u us=%llu coolant=%u rpm=%u mv=%u hz=%u next=%u cost=%u move=%u why=%u lag=%u\n",
        run.valid,(unsigned long long)rx.at,raw,run.rpm,run.mv,hz,pace.hz,e.rx-e.sent[0],unsigned(move),pace.why,pace.lag);
      const unsigned expected=58+digits(run.valid)+digits(rx.at)+digits(raw)+digits(run.rpm)+
        digits(run.mv)+digits(hz)+digits(pace.hz)+digits(e.rx-e.sent[0])+1+10+digits(pace.why)+digits(pace.lag);
      if(written!=expected || !emitEntry(run.valid,e)) return endRun("USB WRITE");
      streamed=run.valid;
      portENTER_CRITICAL(&mux);
      gapOpen=pace.reason==adaptive::None;
      portEXIT_CRITICAL(&mux);
      waitingLate=false;
      if(pace.why&128) {
        meter={};
        displaySource.prompt("LATE / NOT LIVE",amber);
        return;
      }
      meter.add(e.rx,hz,pace.hz);
      displaySource.logged(displayRequest,run,e,streamed,confirmedParts,armedAt,meter,pace.hz,
                           drivingSelected && displayTask.drivingAvailable());
    } else {
      const int written=Serial.printf("r29 SAMPLE n=%u us=%llu coolant=%u rpm=%u mv=%u\n",run.valid,
        (unsigned long long)rx.at,raw,run.rpm,run.mv);
    }
  }
  // No pending request or split sample here. A partial write is a
  // control failure. Leave that record available for the stop report.
  if(adaptiveIdle && run.phase==Gap && archived>exportedLoss && lossAt(exportedLoss).number<=run.valid &&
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
       at>=run.deadline() || (!(pace.why&128) && !run.fresh(at)) || !idleBus() || !freshLink() || cancelled())
      return endRun("FINAL CHECK");
    run.phase=Complete;
    return endRun(nullptr);
  }
  // Do not start a two-part request without its full reply window. The
  // final quiet gap needs no new request and may still complete normally.
  if((run.phase==Quiet || run.phase==Gap) && run.attempts<run.limit &&
      at>run.deadline()-(adaptiveIdle?adaptive::liveLimit:responseWindow())) return endRun("SESSION TIMEOUT");
  portENTER_CRITICAL(&mux);
  gapOpen=false;
  const bool suspended=paused() || (trial.event && !trial.qualified);
  portEXIT_CRITICAL(&mux);
  if(suspended) return;
  if(run.phase==Quiet || run.phase==Gap) displayRequest=displaySource.token;
  step(Tick,at);
  if(run.phase==Failed) return endRun("TIMEOUT");
  if(run.phase==Complete) return endRun(idleBus() && freshLink()?nullptr:"STALE / EXTRA");
  if(run.phase==TxFirst && (!sendPart(0) || !sendPart(1))) {
    if(!fault && paused() && pauseRx.negative && run.phase==Gap) {
      const unsigned n=pauseRx.number, at=uint32_t(pauseRx.at-armedAt);
      displaySource.prompt("ACK MISS / PAUSED",amber);
      if(Serial.printf("MISS n=%u at=%u\n",n,at)!=12+digits(n)+digits(at)) return endRun("USB WRITE");
      return;
    }
    return endRun("TX STOP");
  }
}

}

#pragma once
// Observation only. No new command, ISR work, display update or control input.
// Sample cumulative counts so a dropped USB line need not lose the totals.
extern "C" __attribute__((noinline,noclone)) void r7c_watch() {
  static int64_t due=0;
  if(active || locked || fault) return;
  const auto now=esp_timer_get_time();
  if(now<due) return;
  due=now+500000;
  if(!Serial || Serial.availableForWrite()<240) return;
  // Repeat the reset record so a late USB listener can identify this boot.
  static int64_t reportAt=0;
  if(now>=reportAt && Serial.availableForWrite()>=240) {
    reportAt=now+5000000;
    Serial.printf("r29 POWER reset=%u priorBoost=%u\n",resetCause,priorBoost);
  }
  portENTER_CRITICAL(&mux);
  const bool ok=startup.watching && !startup.closed && !fault;
  const unsigned state=recent.state(esp_timer_get_time());
  const auto good=recent.last,progress=recent.progress;
  const auto stamp=esp_timer_get_time();
  const auto events=startup.events,rx=startup.frames,cbb=startup.cbb;
  const auto fast=startup.fastSame,changes=cadence[0].changed,near=cadence[0].near10;
  const auto lastFault=startup.last,lastTarget=startup.previous;
  portEXIT_CRITICAL(&mux);
  if(!ok) return;
  Serial.printf("r29 WATCH us=%llu state=%u events=%u rx=%u cbb=%u fast=%u changed=%u near10=%u err_us=%llu cbb_us=%llu link_us=%llu progress_us=%llu\n",
                (unsigned long long)stamp,state,events,rx,cbb,fast,changes,near,
                (unsigned long long)lastFault,(unsigned long long)lastTarget,
                (unsigned long long)good,(unsigned long long)progress);
}


static void vehicleLoop() {
  if(bootStage!=BootStage::Done) r8r_boot_tick();
  else { pollReader(); r7c_watch(); }
  delay(1);
}

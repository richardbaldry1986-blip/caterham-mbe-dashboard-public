#pragma once
#include "hal/twai_hal.h"
#include "soc/twaifd_reg.h"
#include "event_logic.hpp"

static_assert(c5::RxDone==TWAIFD_RXI_INT_ST && c5::Bus==TWAIFD_BEI_INT_ST && c5::Overrun==TWAIFD_DOI_INT_ST &&
              c5::Full==TWAIFD_RXFI_INT_ST && c5::Arb==TWAIFD_ALI_INT_ST &&
              c5::Rx==TWAIFD_RBNEI_INT_ST && c5::TxOk==TWAIFD_TXI_INT_ST &&
              c5::TxDone==TWAIFD_TXBHCI_INT_ST && c5::State==TWAIFD_FCSI_INT_ST &&
              c5::Warning==TWAIFD_EWLI_INT_ST);
static_assert(TWAI_HAL_EVENT_BUS_ERR==128 && TWAI_HAL_EVENT_ARB_LOST==256 &&
              TWAI_HAL_EVENT_RX_BUFF_FRAME==512 && TWAI_HAL_EVENT_TX_BUFF_FREE==1024 &&
              TWAI_HAL_EVENT_TX_SUCCESS==4096 && TWAI_HAL_EVENT_BUS_OFF==1 &&
              TWAI_HAL_EVENT_ERROR_PASSIVE==32 && TWAI_HAL_EVENT_ERROR_ACTIVE==64 &&
              TWAI_HAL_EVENT_ERROR_WARNING==8);
static_assert(TWAIFD_REC_VAL_S==0 && TWAIFD_TEC_VAL_S==16 && TWAIFD_EW_LIMIT_S==0 &&
              TWAIFD_BOF_S==18 && TWAIFD_ERP_S==17 && TWAIFD_ERR_TYPE_S==5 &&
              TWAIFD_ERR_POS_S==0 && TWAIFD_CDO==8);

struct C5Registers {
  twaifd_dev_t *d;
  uint32_t readIrq() { return d->int_stat.val; }
  uint32_t readCounters() { return d->rec_tec.val; }
  uint32_t readCapture() { return d->err_capt_retr_ctr_alc_ts_info.val; }
  // DOI requires clearing DOR before W1C. CDO alone, never flush the FIFO.
  void clearOverrun() { d->command.val=TWAIFD_CDO; }
  void clearIrq(uint32_t bits) { d->int_stat.val=bits; }
};

// Single TWAI controller. Consumed synchronously by on_error inside the same
// driver ISR, before the next receive drain. No task reads this variable.
static c5::Sample pendingIrq{};
// First normal-mode error and first unsuccessful TX completion. The HAL
// events are definitive for dispatch. The earlier IRQ read can race arrival.
// Sample read-only registers only. The IDF still owns W1C and all callbacks.
struct NormalTrace {
  uint32_t events,pre,capture,counters,tx,status;
  int64_t at;
};
// Snapshot the RX count before IDF dispatches any callback in this batch.
// A co-delivered frame may be drained before onError.
namespace { static uint32_t normalRx=0,rxBeforeLoss=0; }
static NormalTrace firstError{},firstFailedTx{},lastError{};
extern "C" uint32_t __real_twai_hal_get_events(twai_hal_context_t*);
extern "C" uint32_t IRAM_ATTR __wrap_twai_hal_get_events(twai_hal_context_t* ctx) {
  if(ctx->dev!=&TWAI0) return __real_twai_hal_get_events(ctx);
  if(!ctx->enable_listen_only) {
    const uint32_t pre=ctx->dev->int_stat.val;
    const uint32_t before=normalRx;
    const uint32_t events=__real_twai_hal_get_events(ctx);
    const bool error=(events&(TWAI_HAL_EVENT_ARB_LOST|TWAI_HAL_EVENT_BUS_ERR));
    const bool failed=(events&TWAI_HAL_EVENT_TX_BUFF_FREE) && !(events&TWAI_HAL_EVENT_TX_SUCCESS);
    if(error || failed) {
      if(events&TWAI_HAL_EVENT_ARB_LOST) rxBeforeLoss=before;
      NormalTrace t{events,pre,ctx->dev->err_capt_retr_ctr_alc_ts_info.val,
        ctx->dev->rec_tec.val,ctx->dev->tx_status.val,ctx->dev->status.val,esp_timer_get_time()};
      if(error) { lastError=t; if(!firstError.events) firstError=t; }
      if(failed && !firstFailedTx.events) firstFailedTx=t;
    }
    return events;
  }
  C5Registers regs{ctx->dev};
  const auto a=c5::take(regs);
  if (a.irq&c5::Sources) {
    pendingIrq=a;
    ctx->errors.val=c5::flags(a);
  }
  uint32_t state=(a.irq&(c5::Warning|c5::State)) ? regs.d->ewl_erp_fault_state.val : 0;
  return c5::events(a,state);
}

// Referencing the real symbol outside the wrapper forces a link failure
// when the required --wrap flag is missing, even with section GC.
static auto volatile requiredLink=&__real_twai_hal_get_events;

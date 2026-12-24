// The ISR can defer idle-event updates to the FreeRTOS timer daemon.
// Disable interrupts first, then drain earlier deferred work before freeing
// its event group. Keep the disabled node if the barrier cannot be proved.
static volatile bool drainedEvents=false;
static void markDrained(void*,uint32_t) { drainedEvents=true; }
extern "C" __attribute__((noinline,noclone)) bool r8r_drain() {
  drainedEvents=false;
  if(xTimerPendFunctionCall(markDrained,nullptr,0,0)!=pdPASS) return false;
  for(int i=0;i<25 && !drainedEvents;++i) vTaskDelay(1);
  return drainedEvents;
}
static __attribute__((noinline,noclone)) bool closeNode() {
  const bool parked=parkTx();
  const bool stopped=!enabled || twai_node_disable(node)==ESP_OK;
  portENTER_CRITICAL(&mux);
  finishingAllowed=false;
  if(stopped) { enabled=false; rxTime.end(); }
  portEXIT_CRITICAL(&mux);
  if(node && stopped && r8r_drain() && twai_node_delete(node)==ESP_OK) node=nullptr;
  const bool safe=parkTx() && parked && stopped && !node;
  if(!safe) { retireFailed=true; fault=true; }
  return safe && !retireFailed;
}

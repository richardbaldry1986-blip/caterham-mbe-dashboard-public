    const bool gap=participating && pauseRx.at;
    const bool checking=normalTrial || gap;
    const bool pendingBus=(TWAI0.int_stat.val&~(c5::Rx|c5::RxDone))==c5::Bus;
    const bool between=paused() || (run.phase==Gap && gapOpen);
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

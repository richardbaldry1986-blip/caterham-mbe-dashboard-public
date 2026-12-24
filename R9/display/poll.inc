    // Only here after both confirmations and a matched fresh response.
    const uint32_t slot=period(hz), late=start-due, previous=hz;
    why=(cost>=25000 ? 1u : 0u) | (late>=slot/10 ? 2u : 0u) |
        (totalLosses!=losses ? 4u : 0u) | (gap ? 8u : 0u) |
        (lag>=slot/10 ? 16u : 0u);
    // Preserve the response for attribution only. Never publish this pair.
    if(cost>=liveLimit || lag>=400000) why|=128;
    // Record every interruption. Only costly or clustered events are pressure.
    // The first start includes normal-mode qualification, not a missed slot.
    const bool handled=(why&12)!=0;
    const bool cluster=handled && older && rx-older<=2000000;
    if(handled) {
      older=cluster?0:newer;
      newer=cluster?0:rx;
    }
    const uint32_t delayUs=count==1?0:late;
    const bool severe=(why&128) || delayUs>=slot || lag>=slot ||
      (gap && pauseAt && start-pauseAt>=200000);
    const bool stress=severe || cluster || cost>=25000 || lag>=slot/10 ||
      delayUs>=(handled?50000u:slot/10);
    losses=totalLosses;
    gap=false;
    ackGap=(why&128)!=0;
    if(fixed) why|=64;
    else if(stress) {
      healthy=0;
      if(severe) {
        hz=5;
        pressure=0;
      } else if(pressure && rx-pressure<=10000000) {
        if(hz>5) hz-=5;
        pressure=0;
      } else pressure=rx;
    } else {
      if(!healthy) healthy=rx;
      if(hz<ceiling && rx-healthy>=3000000) {
        hz+=5;
        why|=32;
        healthy=rx;
        pressure=0;
      }
    }
    // Start a new slot after an overrun, never repay missed ticks.
    due=(cost+lag>=slot ? rx+lag : start)+period(hz);
    const Decision change=hz>previous ? Up : hz<previous ? Down : Collect;

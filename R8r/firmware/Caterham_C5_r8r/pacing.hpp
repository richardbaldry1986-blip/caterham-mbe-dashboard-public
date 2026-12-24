#pragma once
#include <stdint.h>

// Read B timing policy only. No hardware access, arming, retry or CAN commands.
// Times are monotonic microseconds relative to arm, within one bounded session.
namespace adaptive {
enum Decision : uint32_t { Collect, Up, Hold, Down, Cruise, Stop };
enum Reason : uint32_t { None, Fault, Order, Deadline, Floor, Stale, Finished };
constexpr uint32_t txWindow=40000, timeout=100000, lifetime=750000, budget=900000000, limit=18000;
// End on the final full interval. Reserve half a second for quiet and
// 20 ms of scheduler margin. Neither a stall nor a fault buys extra time.
constexpr uint32_t cutoff=budget-520000;
// Leave 10 ms between the last eligible due time and the hard send
// cutoff. A slightly late tick must still pass every send-time guard.
constexpr uint32_t planEnd=cutoff-10000;
static_assert(limit>=budget/50000);
constexpr uint32_t period(uint32_t hz) { return (1000000u+hz-1)/hz; }

struct Pacer {
  uint32_t hz=10, ceiling=10, due=500000, start=0, last=0, count=0, clock=0;

  bool outstanding=false;
  Reason reason=None;

  Decision stop(Reason why) {
    if(reason==None) reason=why;
    return Stop;
  }
  // Eligibility is advisory. The session must ALSO be armed, healthy,
  // free of queued replies, and have confirmed both parts of the last read.
  bool ready(uint32_t now) {
    if(reason!=None) return false;
    if(now<clock) {stop(Order); return false;}
    clock=now;
    if(now>=budget || (outstanding && now-start>=timeout)) {stop(Deadline); return false;}
    if(count && now-last>=lifetime) {stop(Stale); return false;}
    if(outstanding || now<due || count>=limit) return false;
    if(now>=cutoff) {stop(Deadline); return false;}
    return true;
  }
  Decision begin(uint32_t now) {
    if(!ready(now)) return stop(Order);
    start=now;
    outstanding=true;
    return Collect;
  }
  // Called only on an attributed, independently validated reply.
  __attribute__((noinline,noclone)) Decision accepted(uint32_t rx) {
    if(reason!=None || !outstanding || rx<=start || rx<clock) return stop(Order);
    const uint32_t cost=rx-start;
    if(cost>=timeout || rx>=budget) return stop(Deadline);
    if(count && rx-last>=lifetime) return stop(Stale);
    outstanding=false;
    clock=last=rx;
    ++count;
    // A slow or interrupted slot never changes the 10 Hz target.
    // Schedule from the actual submission so there is no catch-up burst.
    due=start+period(10);
    if(due>=planEnd) {
      due=start+500000;
      return stop(Finished);
    }
    return Collect;
  }
};
}

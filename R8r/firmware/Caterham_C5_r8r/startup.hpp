#pragma once
// Protected by mux. History is retained for reporting, not used as a lifetime veto.
namespace dash {
constexpr uint32_t broadcast=0x0cbb0001;
struct Startup {
  int64_t first,last,previous;
  uint32_t events,frames,cbb,fastSame,lo,hi;
  bool watching,closed;
  uint32_t kinds[5],firstCode,lastCode;
  __attribute__((always_inline)) inline bool note(c5::Sample a,int64_t now) {
    if(!watching || closed) return false;
    if(!events) { first=now; firstCode=a.capture&255; }
    last=now; lastCode=a.capture&255; ++events;
    if((a.irq&c5::Sources)!=c5::Bus ||
       a.irq&(c5::Warning|c5::State|c5::TxOk|c5::TxDone) ||
       a.rec() || a.tec() || a.type()>4) return false;
    ++kinds[a.type()];
    return true;
  }
  __attribute__((always_inline)) inline void frame(int64_t now,bool target,const uint8_t *p) {
    if(!watching) return;
    ++frames;
    if(!target) return;
    uint32_t a,b;
    __builtin_memcpy(&a,p,4); __builtin_memcpy(&b,p+4,4);
    if(cbb && now>=previous && now-previous<1000 && lo==a && hi==b) ++fastSame;
    ++cbb; lo=a; hi=b; previous=now;
  }
};

// Current activity, independent of diagnostic replies and deliberate commands.
// These are conservative commissioning criteria, not MBE timing requirements.
// A gap, stalled progress or protocol event invalidates the whole window.
struct Baseline {
  int64_t last;
  unsigned run,epoch;
  __attribute__((always_inline)) inline void reset() {
    if(run) ++epoch;
    run=0; last=0;
  }
  // The captured FF 00 ... pattern can permit only a manual comparison.
  // It can never qualify a diagnostic request.
  __attribute__((always_inline)) inline void target(int64_t at,const Startup& s) {
    if(s.lo!=0xff || s.hi!=0) { reset(); return; }
    if(run && (at-last<200 || at-last>=1000)) reset();
    ++run; last=at;
  }
  bool current(int64_t now) const {return run>=8 && now>=last && now-last<50000;}
};

struct Recent {
  static constexpr int64_t maxGap=200000, span=500000;
  int64_t start,last,progress;
  uint32_t count,transitions,epoch;
  uint32_t lastId,low,high,length;
  enum State : unsigned { Waiting, Gathering, Ready, Stale, Repeat, Errors, Busy };
  State why;
  __attribute__((always_inline)) inline void reset(State reason) {
    start=last=progress=0;
    count=transitions=0;
    ++epoch; why=reason;
  }
  __attribute__((always_inline)) inline bool observe(int64_t now,uint32_t id,unsigned dlc,
                                                    const uint8_t* bytes,bool fastTarget) {
    // Caller provides a zero-padded 8-byte classical data buffer.
    uint32_t a,b;
    __builtin_memcpy(&a,bytes,4); __builtin_memcpy(&b,bytes+4,4);
    const bool same=count && lastId==id && length==dlc && low==a && high==b;
    if(fastTarget || (same && now>=last && now-last<1000)) {
      reset(Repeat); return false;
    }
    if(count && (now<last || now-last>=maxGap || now-progress>=maxGap)) reset(Stale);
    if(!count) start=progress=now;
    else if(!same || (id==(0x80000000u|broadcast) && dlc==8 &&
                      now-last>=5000 && now-last<=100000)) {
      // A slower periodic target can be unchanged with the engine off.
      ++transitions; progress=now;
    }
    lastId=id; length=dlc; low=a; high=b; last=now; ++count;
    return true;
  }
  State state(int64_t now) const {
    if(!count) return why;
    if(now<last || now-last>=maxGap || now-progress>=maxGap) return Stale;
    if(last-start>=span && transitions>=2 && count>=4) return Ready;
    return why==Waiting?Gathering:why;
  }
};
}

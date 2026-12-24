#pragma once
// Decision layer only. Include after session.hpp and startup.hpp. No command
// or driver access. A slot is never a retry of an existing transmission.
namespace dash::recovery {
enum class State { Hold, Backoff, FreshSlot };

// No published #992ab94K receive-side bound found. Zero means unknown.
// Never substitute adapter timeouts, station idle time or link activity.
constexpr uint32_t sigmaExpiryUs=0;

struct FirstFailure {
    uint32_t number, phase, start, irq, rejected;
    uint32_t flags, events, pre, capture, counters, tx, status;
    uint32_t accepted, issued, confirmed, hardwareTx, arbitrationLosses;
    bool negativeCompletion, secondIssued;

    bool isolated(const Session& s) const {
        return s.limit==adaptive::limit && s.valid && number==s.valid+1 &&
               s.attempts==number && s.phase==TxFirst && phase==TxFirst &&
               s.fresh(rejected) && s.now<=rejected && s.start<=start && start>s.stamp &&
               irq>start && rejected>=irq && rejected-s.start<adaptive::txWindow &&
               negativeCompletion && !secondIssued && flags==0x10 &&
               events==0x480 && pre==0x840 && (capture&255)==0x65 &&
               counters==(8u<<16) && tx==0x8886 && status==0x7002c &&
               confirmed==2*s.valid && hardwareTx==confirmed &&
               accepted==issued && confirmed<issued && arbitrationLosses<issued &&
               issued-confirmed==arbitrationLosses+1;
    }
};

// Offline accounting after a single failed first submission. Compare only
// settled snapshots taken after all callbacks for a frame have completed.
// No register writes. Receiving traffic does not pay down a TX error.
struct Counts {
    uint32_t issued, confirmed, hardwareTx, arbitrationLosses, counters;
    bool errorActive;

    bool unchanged(const FirstFailure& f) const {
        return errorActive && issued==f.issued && confirmed==f.confirmed &&
               hardwareTx==f.hardwareTx && arbitrationLosses==f.arbitrationLosses &&
               counters==f.counters;
    }
};

class Accounting {
    Counts last;
    bool valid;
public:
    Accounting(const Session& session,const FirstFailure& f,const Counts& snapshot)
        :last(snapshot),valid(f.isolated(session) && snapshot.unchanged(f)) {}

    // Exactly one normal submission per observation. A proven arbitration
    // loss consumes a submission but neither a confirmation nor a TEC step.
    bool observe(const Counts& next,bool arbitrationLost) {
        const unsigned success=arbitrationLost?0:1;
        unsigned tec=last.counters>>16;
        if(tec && success) --tec;
        valid=valid && next.errorActive && next.issued==last.issued+1 &&
            next.confirmed==last.confirmed+success && next.hardwareTx==next.confirmed &&
            next.arbitrationLosses==last.arbitrationLosses+unsigned(arbitrationLost) &&
            next.counters==(tec<<16);
        if(valid) last=next;
        return valid;
    }

    bool paired(const Session& s) const {
        return valid && s.phase==Gap && s.valid+1==s.attempts &&
               last.confirmed==2*s.valid &&
               last.issued==last.confirmed+last.arbitrationLosses+1;
    }
};

// Evidence has to come from a contiguous new window. The caller must
// latch control loss, conflicting diagnostics and new bus faults.
class Pause {
    Recent recent{};
    const FirstFailure failure;
    uint32_t expiry, last, failed, targets=0, targetAt=0;
    State state;
public:
    Pause(const Session& s,const FirstFailure& f,uint32_t bound=sigmaExpiryUs)
        :failure(f),expiry(bound),last(f.rejected),failed(f.rejected),
         state(bound && f.isolated(s)?State::Backoff:State::Hold) {}

    void frame(uint32_t now,uint32_t id,unsigned length,const uint8_t* bytes,bool burst) {
        if(state!=State::Backoff) return;
        const uint32_t address=id&0x1fffffff;
        if(!bytes || !length || length>8 || now<last || address==request ||
           address==response || now==failed || burst) {
            state=State::Hold;
            return;
        }
        last=now;
        const auto epoch=recent.epoch;
        uint8_t data[8]={};
        __builtin_memcpy(data,bytes,length);
        if(!recent.observe(now,id,length,data,false)) {
            state=State::Hold;
            return;
        }
        if(epoch!=recent.epoch) targets=targetAt=0;
        if(id==(broadcast|0x80000000u) && length==8) {
            ++targets;
            targetAt=now;
        }
    }

    State check(uint32_t now,bool control,bool clean,bool pending,const Counts& snapshot) {
        if(state!=State::Backoff || !control || !clean || !snapshot.unchanged(failure) || now<last ||
           now>=adaptive::planEnd) return state=State::Hold;
        last=now;
        if(now-failed<1000000 || now-failed<=expiry || pending ||
           targets<40 || now-targetAt>=50000 || recent.state(now)!=Recent::Ready)
            return state;
        state=State::Hold; // Consume once. No stored grant.
        return State::FreshSlot;
    }
};
}

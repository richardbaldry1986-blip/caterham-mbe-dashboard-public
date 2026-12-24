// Offline policy experiment only. No CAN, serial, arm or command path.
#undef NDEBUG
#include "test_policy.hpp"
#include "../../../R8r/firmware/Caterham_C5_r8r/session.hpp"
#include "../../../R8r/firmware/Caterham_C5_r8r/meter.hpp"
#include "../../../R8r/firmware/Caterham_C5_r8r/event_logic.hpp"
#include "../../../R8r/firmware/Caterham_C5_r8r/startup.hpp"
#include "../ack_recovery.hpp"
#include <cassert>
#include <cstdio>
#include <initializer_list>

using namespace dash;
using adaptive::Pacer;
using namespace dash::recovery;

static void traffic(Pause& p,uint32_t start,unsigned count=100) {
    for(unsigned i=1;i<=count;++i) {
        uint8_t bytes[8]={uint8_t(i)};
        p.frame(start+10000*i,0x80000000u|broadcast,8,bytes,false);
    }
}

static void exercise(unsigned valid,unsigned last,unsigned start,unsigned reject) {
    // Model a failed first frame without inventing a confirmation or a reply.
    Session s{};
    s.limit=adaptive::limit;
    s.phase=TxFirst;
    s.valid=valid;
    s.attempts=valid+1;
    s.stamp=last;
    s.start=start;
    s.now=reject;
    assert(s.stamp<s.start && s.start<reject);
    const auto wake=reject+1000000;
    assert(!s.fresh(wake));
    // Timing from each vehicle run. r8o did not retain a terminal snapshot.
    // The completion callback is an explicit synthetic input in all cases.
    FirstFailure f{valid+1,TxFirst,start,reject-2,reject,0x10,0x480,0x840,
                   0x1f280065,8<<16,0x8886,0x7002c,
                   valid*2+8,valid*2+8,valid*2,valid*2,7,true,false};
    if(valid==47) {
        f.events=0;
        assert(!f.isolated(s));
        puts("Read 48: missing terminal evidence held");
        return;
    }
    assert(f.isolated(s));
    Counts counts{f.issued,f.confirmed,f.hardwareTx,f.arbitrationLosses,f.counters,true};
    for(unsigned i=0;i<6;++i) {
        Pause altered(s,f,900000);
        traffic(altered,reject);
        auto changed=counts;
        switch(i) {
        case 0: changed.counters=0;break; // no successful sends during backoff
        case 1: changed.errorActive=false;break;
        case 2: ++changed.hardwareTx;break;
        case 3: ++changed.issued;break;
        case 4: ++changed.confirmed;break;
        case 5: ++changed.arbitrationLosses;break;
        }
        assert(altered.check(wake,true,true,false,changed)==State::Hold);
        assert(altered.check(wake,true,true,false,counts)==State::Hold);
    }
    Pause unknown(s,f);
    traffic(unknown,reject);
    assert(unknown.check(wake,true,true,false,counts)==State::Hold);
    for(unsigned i=0;i<8;++i) {
        auto bad=f;
        switch(i) {
        case 0: bad.secondIssued=true;break;
        case 1: bad.phase=TxSecond;break;
        case 2: ++bad.hardwareTx;break;
        case 3: bad.negativeCompletion=false;break;
        case 4: bad.events|=0x100;break;
        case 5: ++bad.accepted;break;
        case 6: bad.irq=start;break;
        case 7: bad.counters=0;break;
        }
        assert(!bad.isolated(s));
    }
    for(unsigned i=0;i<5;++i) {
        Pause interrupted(s,f,900000);
        traffic(interrupted,reject,50);
        uint8_t bytes[8]={};
        if(i<2) interrupted.frame(reject+510000,i?request:response,8,bytes,false);
        if(i==4) interrupted.frame(reject+510000,broadcast,8,bytes,true);
        assert(interrupted.check(reject+520000,i!=2,i!=3,false,counts)==State::Hold);
        traffic(interrupted,reject+520000);
        assert(interrupted.check(wake+520000,true,true,false,counts)==State::Hold);
    }
    Pause delayed(s,f,1200000);
    traffic(delayed,reject);
    assert(delayed.check(wake,true,true,false,counts)==State::Backoff);
    traffic(delayed,wake,20);
    assert(delayed.check(wake+200000,true,true,false,counts)==State::Backoff);
    assert(delayed.check(wake+200001,true,true,false,counts)==State::FreshSlot);
    Pause stale(s,f,900000);
    traffic(stale,reject,80);
    assert(stale.check(wake,true,true,false,counts)==State::Backoff);
    // A long break requires a whole new window, including target counts.
    traffic(stale,wake,39);
    assert(stale.check(wake+390000,true,true,false,counts)==State::Backoff);
    assert(stale.check(adaptive::planEnd,true,true,false,counts)==State::Hold);
    Pause rollback(s,f,900000);
    traffic(rollback,reject);
    assert(rollback.check(wake-1,true,true,false,counts)==State::Hold);
    Pause b(s,f,900000);
    traffic(b,reject,99);
    assert(b.check(wake-1,true,true,false,counts)==State::Backoff);
    assert(b.check(wake,true,true,true,counts)==State::Backoff);
    assert(b.check(wake,true,true,false,counts)==State::FreshSlot);
    assert(b.check(wake+1,true,true,false,counts)==State::Hold);
    // Synthetic independent exchange after the modelled peer discarded
    // its partial frame. The original session clock and attempt count stand.
    unsigned abandoned=s.attempts;
    Accounting ledger(s,f,counts);
    Accounting corrupt(s,f,counts);
    auto extra=counts;
    ++extra.issued;
    ++extra.hardwareTx;
    ++extra.confirmed;
    extra.counters=0;
    assert(!corrupt.observe(extra,false));
    extra.counters=7u<<16;
    assert(!corrupt.observe(extra,false));
    auto success=[&] {
        ++counts.issued;
        ++counts.confirmed;
        ++counts.hardwareTx;
        if(counts.counters) counts.counters-=1u<<16;
        assert(ledger.observe(counts,false));
    };
    s.phase=Gap;
    s.rpm=s.mv=s.tenths=0;
    adaptiveDue=wake;
    Pacer pace;
    pace.hz=5;
    pace.due=wake;
    adaptive::Meter meter;
    const uint8_t bytes[]={7,129,220,93,128,19,185,5};
    for(unsigned i=0;i<=300;++i) {
        unsigned t=pace.due;
        assert(pace.begin(t)==adaptive::Collect);
        r7_step(&s,Tick,t,0,nullptr);
        assert(s.phase==TxFirst && s.attempts==abandoned+i+1);
        if(i==1) {
            ++counts.issued;
            ++counts.arbitrationLosses;
            assert(ledger.observe(counts,true) && counts.counters==(6u<<16));
        }
        success();
        r7_step(&s,Sent,t+340,0,nullptr);
        success();
        r7_step(&s,Sent,t+1100,1,nullptr);
        assert(s.phase==Await && s.valid==valid+i);
        r7_step(&s,Reply,t+1900,response,bytes);
        assert(s.phase==Gap && s.valid==valid+i+1 && s.mv==381);
        assert(ledger.paired(s) && (counts.counters==0)==(i>=3));
        auto hz=pace.hz;
        assert(pace.accepted(s.stamp)!=adaptive::Stop);
        meter.add(s.stamp,hz,pace.hz);
        if(!i) assert(!meter.tenths(s.stamp));
        assert(pace.hz==(i<50?5u:i<150?10u:i<300?15u:20u));
        adaptiveDue=pace.due;
    }
    printf("Read %u: unknown expiry held, simulated expiry recovered at 5/10/15/20 Hz\n",abandoned);
}

int main() {
    adaptiveIdle=true;
    exercise(47,5148668,5247630,5247959);
    exercise(1036,106094904,106193642,106193964);
    exercise(887,69844438,69943620,69943953);
    // A shape-valid late response inside the next Await window has no
    // transaction number. Delaying alone cannot resolve a second-frame loss.
    Session s{};
    s.limit=adaptive::limit;
    s.phase=Await;
    s.start=2000000;
    s.now=s.confirmed=s.start+1100;
    const uint8_t old[]={7,129,220,93,128,19,185,5};
    r7_step(&s,Reply,s.start+1900,response,old);
    assert(s.valid==1);
    puts("Ambiguous late reply accepted by decoder alone: preserve attribution guard");
}

#pragma once
// Generated data only. Canonical F8 B layout and a proposed, shorter
// air/supply layout. These are reply fixtures, never CAN requests.
namespace tests {
using namespace study;
constexpr Reply b={0x0cbe0111,true,false,8,{7,0x81,0x33,0xc3,0x40,0x16,0x40,0x04}};
constexpr Reply pair={0x0cbe0111,true,false,8,{5,0x81,0xa6,0x42,0x00,0xb3,0xaa,0x55}};

inline void acquisition() {
    int previous=-1;
    for(unsigned raw=0;raw<65536;++raw) {
        int mv=millivolts(raw);
        CHECK(mv==int(0.5+raw*5000.0/65535));
        CHECK(temperature(raw)==int(0.5+raw*160.0/65535)-30);
        int displayed=span(mv);
        if(mv<366 || mv>4468) CHECK(displayed==missing);
        else {
            CHECK(displayed>=previous && displayed<=100);
            previous=displayed;
        }
    }
    CHECK(previous==100 && temperature(65536)==missing && millivolts(65536)==missing);
    CHECK(span(380)==0 && span(2415)==50 && span(4450)==100);
    CHECK(span(365)==missing && span(4469)==missing);
    Preview unverified{};
    unverified.inlet(17062,100,false);
    unverified.throttle(2415,100,false);
    CHECK(!unverified.air.valid && !unverified.estimate.valid);
    unverified.inlet(17062,100,true);
    unverified.throttle(2415,100,true);
    CHECK(!unverified.air.fresh(99) && !unverified.estimate.fresh(99));
    Replay r;
    CHECK(!r.expect(Group::Fast,0) && !r.receive(b,1));
    CHECK(r.begin(0) && r.expect(Group::Fast,0) && r.receive(b,2));
    CHECK(r.mv==435 && r.preview.select(r.data,2).throttle==1);
    CHECK(r.expect(Group::AirSupply,50) && r.receive(pair,52));
    CHECK(r.preview.select(r.data,52).intake==12 && r.data.batteryMv.value==13985);
    CHECK(!r.data.intakeVerified && !r.data.throttleCalibrated);
    CHECK(drive::select(r.data,52).throttle==missing && drive::select(r.data,52).intake==missing);
    for(unsigned t=100;t<=1500;t+=100) CHECK(r.expect(Group::Fast,t) && r.receive(b,t+2));
    CHECK(r.preview.select(r.data,1551).intake==12);
    CHECK(r.preview.select(r.data,1552).intake==missing && r.preview.select(r.data,1552).battery==missing);
    CHECK(!r.tick(2002) && r.error==Error::Deadline && r.mv==missing);
    CHECK(!r.begin(2010) && !r.receive(pair,2011));

    for(int fault=0;fault<13;++fault) {
        Replay q;
        CHECK(q.begin(0) && q.expect(Group::Fast,0) && q.receive(b,3));
        CHECK(q.expect(Group::AirSupply,50) && q.receive(pair,53));
        if(fault==0) CHECK(!q.receive(pair,54)); // duplicate
        else {
            CHECK(q.expect(Group::AirSupply,100));
            auto bad=pair;
            switch(fault) {
            case 1: bad.id++; break;
            case 2: bad.extended=false; break;
            case 3: bad.remote=true; break;
            case 4: bad.dlc=6; break;
            case 5: bad.bytes[0]=7; break;
            case 6: bad.bytes[1]=0x7f; break;
            case 7: CHECK(!q.expect(Group::Fast,101)); break;
            case 8: CHECK(!q.tick(140)); break;
            case 9: CHECK(!q.receive(pair,99)); break;
            case 10: CHECK(!q.receive(pair,100)); break;
            case 11: q.stop(); break;
            case 12: CHECK(!q.receive(pair,140)); break;
            }
            CHECK(!q.receive(bad,103));
        }
        CHECK(!q.enabled && q.error!=Error::None && !q.data.ecuOnline);
        CHECK(!q.preview.air.valid && !q.preview.estimate.valid && !q.data.batteryMv.valid);
        CHECK(q.fastCount==1 && q.slowCount==1 && !q.expect(Group::Fast,200));
    }
    Replay wrong;
    CHECK(wrong.begin(0) && wrong.expect(Group::Fast,1) && !wrong.receive(pair,2));
    SlotPlan delayed;
    CHECK(delayed.choose(0)==Group::Fast && delayed.choose(499)==Group::Fast);
    CHECK(delayed.choose(510)==Group::AirSupply && delayed.choose(1500)==Group::Fast);
    CHECK(delayed.choose(6000)==Group::AirSupply && delayed.choose(6050)==Group::Fast);
    // Synthetic 20 slots/s, one substitution each second. Never overlap
    // exchanges, never skip a failed or missing reply by blindly retrying.
    Replay mixed;
    SlotPlan slots;
    constexpr unsigned epoch=0xffffe000u;
    CHECK(mixed.begin(epoch));
    unsigned maxGap=0,lastFast=0;
    for(unsigned i=0;i<18000;++i) {
        const unsigned now=epoch+50*i;
        const auto group=slots.choose(now);
        const bool slow=group==Group::AirSupply;
        CHECK(slow==(i%20==10));
        CHECK(mixed.expect(group,now));
        CHECK(mixed.receive(slow?pair:b,now+2));
        if(!slow) {
            if(i && now-lastFast>maxGap) maxGap=now-lastFast;
            lastFast=now;
        }
        if(i>=10) CHECK(mixed.preview.select(mixed.data,now+2).intake==12);
        if(i%10==0) {
            update.data=mixed.data;
            update.trial=mixed.preview;
            checkFrame(now+2);
        }
    }
    CHECK(mixed.fastCount==17100 && mixed.slowCount==900 && maxGap==100);
    CHECK(!mixed.expect(Group::Fast,epoch+900000u));
    CHECK(!mixed.preview.air.valid && !mixed.data.ecuOnline);
    std::puts("PASS all raw words, invalid replies, cancellation, expiry and 17,100 B + 900 air slots");
}
} // namespace tests

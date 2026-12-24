#undef NDEBUG
#include "test_policy.hpp"
#include <cstdio>
#include <initializer_list>
#include <cassert>
using namespace adaptive;
static Decision pair(Pacer& p,unsigned late=0,unsigned cost=1904,unsigned lag=0) {
    assert(p.ready(p.due+late));
    assert(p.begin(p.due+late)==Collect);
    assert(!p.ready(p.start));
    p.lag=lag;
    return p.accepted(p.start+cost);
}
int main(int argc,char**) {
    Pacer p;
    if(argc==3) threeMinutes();
    p.fixed=argc==2;
    if(!p.fixed) {
        Pacer late;
        pair(late);
        assert(pair(late,0,500000)==Down && (late.why&128));
        assert(pair(late,0,1499999)==Collect && (late.why&128));
        assert(pair(late,0,1500000)==Stop && late.reason==Deadline);
        Pacer stale;
        pair(stale);
        stale.gap=true;
        assert(!stale.ready(stale.last+lifetime) && stale.reason==Stale);
        Pacer resumed;
        pair(resumed);
        resumed.gap=resumed.ackGap=true;
        assert(pair(resumed,2040000,450000)==Down && !resumed.ackGap);
        assert(!resumed.ready(resumed.last+lifetime) && resumed.reason==Stale);
        Pacer quick;
        assert(pair(quick,140000)==Collect && quick.hz==10);
        quick.gap=true;
        quick.pauseAt=quick.due-10000;
        assert(pair(quick,23000)==Collect && quick.why==10 && quick.healthy);
        ++quick.totalLosses;
        assert(pair(quick)==Collect && quick.why==4 && quick.healthy);
        ++quick.totalLosses;
        assert(pair(quick)==Collect && quick.pressure && !quick.healthy);
        quick.gap=true;
        quick.pauseAt=quick.due-180000;
        assert(pair(quick,20000)==Down && quick.hz==5);
        Pacer a;
        for(int i=0;i<31;++i) pair(a);
        assert(a.hz==15);
        for(int i=0;i<45;++i) pair(a);
        assert(a.hz==20);
        for(unsigned h:{15u,10u,5u}) {
            assert(pair(a,period(a.hz)/10)==Collect);
            assert(pair(a,period(a.hz)/10)==Down && a.hz==h);
        }
        while(a.hz<20) { assert(a.reason==None); pair(a); }
        a.gap=true;
        assert(pair(a,520000)==Down && a.hz==5 && a.why==10);
        while(a.hz<20) { assert(a.reason==None); pair(a); }
        assert(pair(a,0,1904,140000)==Down && a.hz==5 && a.due==a.last+340000);
        while(a.hz<20) { assert(a.reason==None); pair(a); }
        assert(pair(a,50000)==Down && a.hz==5);
        assert(a.begin(a.due)==Collect && !a.ready(a.start+timeout) && a.reason==Deadline);
    }
    while(p.reason==None) {
        unsigned i=p.count+1;
        unsigned cost=i==26?1150000:i==25?450000:(i>=300 && i<=305)?65000:1904;
        unsigned lag=i==800?850000:0;
        auto rate=p.hz;
        if(argc==3 && i==25) p.totalLosses=2;
        if(i==25 || i==28) p.gap=p.ackGap=true;
        auto move=pair(p,i==25?2040000:i==28?1020000:0,cost,lag);
        assert(p.allowed() && (!p.fixed || p.hz==10));
        printf("r20 SAMPLE n=%u us=%u coolant=24000 rpm=900 mv=389 hz=%u next=%u cost=%u move=%u why=%u lag=%u\n",
               i,3621594+p.last,rate,p.hz,cost,unsigned(move),p.why,lag);
        printf("%u,%u,%u,%u,%u,%u,0781C05DEC138403\n",i,p.start,p.start+300,p.start+750,p.start+1050,p.last);
    }
    assert(p.reason==Finished && p.due<=budget && !p.ready(p.due));
}



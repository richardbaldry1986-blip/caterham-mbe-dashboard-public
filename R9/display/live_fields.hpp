#pragma once
// The throttle remains in volts until calibration. The driving page shows
// achieved rate only. Commissioning details stay with the operator.
namespace commission {
struct LiveFields {
    uint32_t epoch=0,count=0;
    unsigned shown=0;
    bool slow=false;
    int shownCv=drive::missing,lastSpeed=drive::missing;
    void draw(const Page& p,const dash::Panel& panel,uint32_t t,bool repaint) {
        if(repaint) { count=0; epoch=0; shownCv=drive::missing; }
        if(!panel.known || p.owner!=Owner::Driving || panel.epoch!=p.epoch) return;
        const auto view=p.screen(t).view(t/1000);
        if(dash::changed(view,panel.visible)) return;
        const bool valid=view.banner==drive::Brand && view.coolant!=drive::missing;
        const uint32_t n=valid?p.pair.count:0;
        // Redrawing the speed band also replaces the small ECU Hz label.
        const bool bandChanged=lastSpeed!=panel.visible.speed;
        lastSpeed=panel.visible.speed;
        if(epoch==p.epoch && count==n && !bandChanged) return;
        // Round the current pair only. No averaging, delay or lifetime extension.
        const int cv=valid?(p.pair.mv+5)/10:drive::missing;
        if(valid && (epoch!=p.epoch || !count || shownCv!=cv)) {
            char value[12];
            snprintf(value,sizeof value,"%u.%02u V",unsigned(cv)/100,unsigned(cv)%100);
            // Opaque six-cell text replaces the previous value without a black flash.
            if(epoch!=p.epoch || !count) screen.fillRect(204,19,116,33,0);
            label(208,23,3,TFT_WHITE,0,value);
        }
        // Loss has already repainted the full header, including the voltage.
        const unsigned rate=valid?p.status.rateTenths:0;
        if(rate!=shown || (rate && (bandChanged || repaint || slow!=p.status.slow))) {
            // Seven opaque cells centred below MPH. Padding erases old digits.
            char line[16]="       ";
            if(rate) snprintf(line,sizeof line,"%2u.%u Hz",rate/10,rate%10);
            label(225,131,2,p.status.slow?amber:0x9535,0,line);
            shown=rate;
            slow=p.status.slow;
        }
        shownCv=cv;
        epoch=p.epoch;
        count=n;
    }
};
}

#pragma once
// Include after the original status painter, decoder, meter and R9 output.
// The producer and the LCD consumer share no mutable reader objects.
namespace commission {
using dash::Owner;
using dash::Page;
using dash::Status;
using dash::PairedB;

struct Painter {
    uint32_t epoch=0;
    bool known=false;
    bool promptPainted=false;
    char promptTitle[sizeof(Status::title)]{};
    uint16_t promptHeading=0;
    template<class Current> void draw(const Page& page,int liveMv,Current current) {
        const auto& v=page.status;
        const bool live=page.owner==Owner::Commissioning && page.pair.count &&
                        liveMv!=drive::missing;
        const bool last=page.owner==Owner::Stop && v.historical;
        // Adjacent prompt epochs share blank gauges. A skipped epoch could
        // have drawn the driving screen, so never reuse across that gap.
        const bool prompt=page.owner==Owner::Prompt && !v.summary && !page.pair.count;
        if(prompt && promptPainted && page.epoch==epoch+1 &&
           v.heading==promptHeading && !strcmp(promptTitle,v.title)) {
            if(!current(page)) return;
            footer(v.line,v.colour);
            epoch=page.epoch;
            return;
        }
        promptPainted=false;
        if(!known || epoch!=page.epoch) {
            statusLayout();
            header(v.title,v.heading);
            known=true;
            epoch=page.epoch;
        }
        if(!current(page)) return;
        if(v.summary) {
            Cadence rows[3]{};
            for(unsigned i=0;i<3;++i) {
                rows[i].count=v.count[i];
                rows[i].fastSame=v.fast[i];
            }
            showSummary(rows,v.peak,v.route,v.events);
        } else if(live) gauges(true,v.rpm,page.pair.tenths,liveMv);
        else if(last) gauges(true,v.rpm,v.tenths,v.mv);
        else gauges(false);
        if(page.owner==Owner::Commissioning && !live) footer("DATA NOT LIVE",amber);
        else footer(v.line,v.colour);
        if(prompt) {
            memcpy(promptTitle,v.title,sizeof promptTitle);
            promptHeading=v.heading;
            promptPainted=true;
        }
    }
};

template<class Sink> struct Source {
    Sink& sink;
    Status card{};
    uint32_t token=0;
    Owner owner=Owner::Prompt;
    int64_t origin=0;

    void title(const char* text,uint16_t colour) {
        snprintf(card.title,sizeof card.title,"%s",text);
        card.heading=colour;
    }
    void line(const char* text,uint16_t colour) {
        snprintf(card.line,sizeof card.line,"%s",text);
        card.colour=colour;
    }
    void select(Owner next,int64_t arm=0) {
        owner=next;
        origin=arm;
        token=sink.select(next,arm,card);
    }
    void prompt(const char* text,uint16_t colour) {
        if(owner==Owner::Lockout) return;
        line(text,colour);
        select(Owner::Prompt);
    }
    void stop(const char* why) {
        card={};
        title(why?why:"STOPPING",amber);
        line("STOP / NOT LIVE",amber);
        select(why?Owner::Fault:Owner::Stop);
    }
    void finish(bool ok,const char* reason,const char* message,const dash::Session& s,
                const Cadence* rows,unsigned route,unsigned events) {
        card={};
        title(ok?"LAST / NOT LIVE":reason,ok?mint:amber);
        line(message,ok?mint:0xfaaa);
        if(ok) {
            card.historical=true;
            card.rpm=s.rpm; card.tenths=s.tenths; card.mv=s.mv;
        } else {
            card.summary=true;
            card.peak=s.peakDelay; card.route=route; card.events=events;
            for(unsigned i=0;i<3;++i) {
                card.count[i]=rows[i].count;
                card.fast[i]=rows[i].fastSame;
            }
        }
        select(ok?Owner::Stop:Owner::Fault);
    }
    // Called only on the reader task, after both log writes. The token is
    // latched before submission. A handover discards late completions.
    template<class Entry>
    void logged(uint32_t requestToken,const dash::Session& s,const Entry& e,
                uint32_t streamed,uint32_t confirmed,int64_t armed,
                const adaptive::Meter& meter,unsigned hz,bool driving=false) {
        if(requestToken!=token || owner==Owner::Stop || owner==Owner::Fault ||
           owner==Owner::Lockout) return;
        auto pair=PairedB::capture(s,token,streamed);
        if(!pair.count || s.phase!=dash::Gap || s.attempts!=streamed ||
           confirmed!=2*streamed || e.rx!=s.stamp || e.done[1]!=s.confirmed ||
           !e.done[0] || e.done[0]>e.sent[1] || e.sent[1]>e.done[1] ||
           e.done[1]>=e.rx || armed<=0 || (origin && origin!=armed)) {
            prompt("DATA NOT LIVE",amber);
            return;
        }
        const bool idleWarning=s.rpm<600 || s.rpm>1800;
        const Owner next=driving && !idleWarning?Owner::Driving:Owner::Commissioning;
        card.rpm=s.rpm;
        if(idleWarning) line("CHECK IDLE RPM",amber);
        else {
            const unsigned rate=meter.tenths(s.stamp);
            card.rateTenths=rate;
            card.slow=rate && rate<hz*9;
            const char sign=meter.health(s.stamp,hz,rate);
            char actual[12]="--.-";
            if(rate) snprintf(actual,sizeof actual,"%u.%u",rate/10,rate%10);
            snprintf(card.line,sizeof card.line,"%s/%uHz %c %02u:%02u #%u",actual,hz,sign,
                     unsigned(s.stamp/60000000),unsigned(s.stamp/1000000%60),unsigned(streamed));
            card.colour=sign=='-' || sign=='!'?amber:sign=='~'?muted:mint;
        }
        if(owner!=next) {
            owner=next;
            origin=armed;
            token=sink.select(next,armed,card,pair);
        } else sink.submit(pair,card);
    }
};
}

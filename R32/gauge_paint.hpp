#pragma once
// LCD worker only. Commissioning, faults and shutdown keep their own screen.
static bool critical(const dash::Page& p,uint32_t at){
    static int prior=-9999;
    static unsigned phase=2;
    if(p.owner!=dash::Owner::Driving || !p.gauges.hot){phase=2;return false;}
    const bool live=p.pair.count && at>=p.pair.replyUs && at-p.pair.replyUs<750000;
    const int n=live?p.pair.tenths:-9999;
    const unsigned pulse=(at/500000)%2;
    if(phase!=pulse || n!=prior){
        const uint16_t bg=pulse?0xf800:0x9000;
        if(phase!=pulse)screen.fillScreen(bg);
        label(52,27,12,0xffff,bg,"HOT");
        char value[16]=" --.- C ";
        if(live)snprintf(value,sizeof value,"%3d.%d C ",n/10,n%10);
        label(40,137,5,0xffff,bg,value);
        label(61,202,3,0xffff,bg,"STOP SAFELY");
        phase=pulse;prior=n;
    }
    return true;
}
static void instrumentDetail(const dash::Page& p,uint32_t at,bool repaint){
    static int lastTemp=-9999,lastAir=-9999,lastV=-1;
    static unsigned alarm=99,epoch=0;
    static bool lastWord=false;
    const auto& g=p.gauges;
    const int t=p.pair.tenths;
    const bool word=t<800 && at%3000000>=2000000;
    repaint=repaint || epoch!=p.epoch;
    epoch=p.epoch;
    if(repaint || lastTemp!=t || lastWord!=word){
        char value[16];
        const int magnitude=t<0?-t:t;
        snprintf(value,sizeof value,"%s%d.%d C",t<0?"-":"",magnitude/10,magnitude%10);
        const char* text=word?(t<600?"COLD":"WARMING"):value;
        int size=strlen(text)>6?3:4;
        screen.fillRect(0,180,158,60,0);
        label((158-int(strlen(text))*6*size)/2,190,size,instruments::coolant(t),0,text);
        lastTemp=t;lastWord=word;
    }
    const bool have=g.available(at);
    int air=have?g.air:-9999,cv=have?int((g.mv+5)/10):-1;
    const unsigned state=have?unsigned(g.volts):0;
    if(repaint || lastAir!=air || lastV!=cv || alarm!=state){
        char line[18]="AIR   -- C";
        if(have)snprintf(line,sizeof line,"AIR %4d C",air);
        screen.fillRect(162,153,158,87,0);
        label(180,157,2,0xffff,0,line);
        const char* title=state==instruments::Under?"LOW VOLTAGE":
                          state==instruments::Over?"HIGH VOLTAGE":"ECU SUPPLY";
        uint16_t tint=!state?0xffff:state>=instruments::Under?instruments::red:instruments::gold;
        label(240-int(strlen(title))*6,179,2,tint,0,title);
        strcpy(line,"--.-- V");
        if(have)snprintf(line,sizeof line,"%2d.%02d V",cv/100,cv%100);
        label(178,204,3,tint,0,line);
        lastAir=air;lastV=cv;alarm=state;
    }
}

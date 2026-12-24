#pragma once
#include <stdint.h>
#include <string.h>
namespace aux {
struct Fix {
  uint32_t at, stamp, mph10, good, lost, bad;
  bool valid;
  bool fresh(uint32_t now,uint32_t limit) const {
    return valid && now-at < limit;
  }
  void update(uint32_t now,uint32_t time,uint32_t mph,bool ok) {
    if(!ok || mph>3000) { valid=false; ++lost; return; }
    if(good && stamp==time) return; // repeating epochs cannot keep speed live
    at=now; stamp=time; mph10=mph; valid=true; ++good;
  }
};
struct Nmea {
  Fix fix;
  char line[128];
  unsigned len;
  static int hex(char c) {
    return c>='0'&&c<='9'?c-'0':c>='A'&&c<='F'?c-'A'+10:-1;
  }
  static bool fixed(const char *p,uint32_t &out,unsigned digits) {
    if(!*p) return false;
    uint32_t a=0,scale=100;
    unsigned i=0;
    while(*p>='0' && *p<='9') {
      if(++i>digits) return false;
      a=10*a+(*p++-'0');
    }
    if(!i) return false;
    out=1000*a;
    if(*p=='.') {
      ++p;
      if(!*p) return false;
      while(*p>='0' && *p<='9') { out+=scale*(*p++-'0'); scale/=10; }
    }
    return !*p;
  }
  void parse(uint32_t now) {
    char* end=strchr(line,'*');
    if(!end || strlen(end)!=3 || hex(end[1])<0 || hex(end[2])<0) { ++fix.bad;return; }
    unsigned crc=0;
    for(char* p=line+1;p<end;p++) crc^=uint8_t(*p);
    if(crc!=unsigned(16*hex(end[1])+hex(end[2]))) { ++fix.bad;return; }
    *end=0;
    if(end-line<7 || strncmp(line+3,"RMC,",4)) return;
    char* f[17]={line};
    int n=1;
    for(char* p=line;p<end && n<17;p++) if(*p==',') { *p=0; f[n++]=p+1; }
    uint32_t t=0,k=0;
    bool ok=n>=10 && !strcmp(f[2],"A") && (n<=12 || !*f[12] ||
      !strcmp(f[12],"A") || !strcmp(f[12],"D") || !strcmp(f[12],"R") || !strcmp(f[12],"F")) &&
      strcspn(f[1],".")==6 && fixed(f[1],t,6) && t/10000000<24 &&
      t/100000%100<60 && t/1000%100<60 && fixed(f[7],k,3) && k<261000;
    // One knot = 1852 metres per hour. Round to 0.1 mph.
    fix.update(now,t,uint32_t((uint64_t(k)*18520+804672)/1609344),ok);
  }
  void feed(uint8_t b,uint32_t now) {
    if(b=='$') len=0;
    if(!len && b!='$') return;
    if(b=='\r' || b=='\n') { line[len]=0; parse(now); len=0; return; }
    if(b<32 || b>126 || len>=sizeof(line)-1) { ++fix.bad; len=0; return; }
    line[len++]=char(b);
  }
};
struct Mini {
  Fix fix;
  uint8_t buf[88];
  unsigned len;
  static uint32_t le(const uint8_t *p) {
    return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);
  }
  void feed(uint8_t v,uint32_t now) {
    static const uint8_t header[]={0xb5,0x62,0xff,1,80,0};
    if(len<6 && v!=header[len]) {len=0; if(v!=0xb5) return;}
    buf[len++]=v;
    if(len<88) return;
    uint8_t a=0,b=0;
    for(unsigned i=2;i<86;i++) { a+=buf[i];b+=a; }
    len=0;
    if(a!=buf[86] || b!=buf[87]) {
      ++fix.bad;
      for(unsigned i=1;i<88;i++) {
        unsigned n=88-i;
        if(!memcmp(buf+i,header,n<6?n:6)) { memmove(buf,buf+i,n); len=n; break; }
      }
      return;
    }
    const uint8_t *p=buf+6;
    uint32_t t=le(p),speed=le(p+48);
    fix.update(now,t,uint32_t((uint64_t(speed)*1000+22352)/44704),
      p[20]==3 && (p[21]&1) && !(p[66]&1) && speed<=134112 && t<604800000);
  }
};
static_assert(sizeof(Fix)==28);
extern "C" __attribute__((noinline,noclone))
uint32_t a1_feed(void* parser,bool ble,const uint8_t* data,uint32_t n,uint32_t ms) {
  for(unsigned i=0;i<n;i++) {
    if(ble) static_cast<Mini*>(parser)->feed(data[i],ms);
    else static_cast<Nmea*>(parser)->feed(data[i],ms);
  }
  Fix &f=ble?static_cast<Mini*>(parser)->fix:static_cast<Nmea*>(parser)->fix;
  return f.fresh(ms,ble?500:2000)?f.mph10:UINT32_MAX;
}
}

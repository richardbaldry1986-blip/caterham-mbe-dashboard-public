#pragma once
// Independent aggregates, delimited by mode and the first attempted Read B.
// No extra I/O in callbacks. The first frame of a phase has no preceding gap.
struct Cadence {
  uint32_t count,fastSame,near10,changed,minUs,maxUs,lo,hi;
  int64_t first,last;
  __attribute__((always_inline)) inline void add(int64_t at,const uint8_t* bytes) {
    uint32_t a,b;
    __builtin_memcpy(&a,bytes,4); __builtin_memcpy(&b,bytes+4,4);
    if(!count) first=at;
    else {
      int64_t gap=at-last;
      uint32_t dt=gap>UINT32_MAX?UINT32_MAX:uint32_t(gap);
      if(count==1 || dt<minUs) minUs=dt;
      if(dt>maxUs) maxUs=dt;
      if(a!=lo || b!=hi) ++changed;
      else if(dt<1000) ++fastSame;
      if(dt>=8000 && dt<=12000) ++near10;
    }
    last=at; lo=a; hi=b; ++count;
  }
};
static_assert(sizeof(Cadence)==48);

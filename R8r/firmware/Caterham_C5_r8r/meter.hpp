#pragma once
#include <stdint.h>
namespace adaptive {
// Last two seconds of validated reply timestamps. At 20 Hz a 40 ms
// variation in response time still fits in 41 slots. Only used for display.
struct Meter {
  static constexpr unsigned capacity=44;
  uint32_t stamp[capacity]{}, first=0, count=0, start=0, changed=0;
  int direction=0;
  void add(uint32_t rx,unsigned rate,unsigned next) {
    if(!count) start=rx;
    while(count && (rx-stamp[first]>2000000 || count==capacity)) {
      first=(first+1)%capacity; --count;
    }
    stamp[(first+count++)%capacity]=rx;
    if(next!=rate) {changed=rx; direction=next<rate?-1:1;}
  }
  uint32_t tenths(uint32_t rx) const {
    if(count<2 || rx-start<2000000 || rx<=stamp[first]) return 0;
    const uint32_t span=rx-stamp[first];
    return ((count-1)*10000000u+span/2)/span;
  }
  char health(uint32_t rx,uint32_t target,unsigned actual) const {
    if(direction && rx-changed<2000000) return direction<0?'-':'+';
    if(!actual) return '~';
    return actual<target*9?'!':' ';
  }
};
}

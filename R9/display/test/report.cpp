// Offline terminal report transport. Does not emulate USB hardware.
#include <initializer_list>
#include <cassert>
#include <cstdint>
#include <cstdarg>
#include <cstdio>
#include <cstring>
struct Sink {
  char bytes[8192]{};
  unsigned used=0,calls=0,fail=0;
  unsigned write(const uint8_t* p,unsigned n) {
    assert(n<=60 && used+n<sizeof bytes);
    ++calls;
    if(fail==calls) --n;
    memcpy(bytes+used,p,n);
    used+=n;
    return n;
  }
} Serial;
static unsigned waits;
static void delay(unsigned n) { assert(n==2); ++waits; }
#include "../report.inc"
int main() {
  char line[250];
  for(int n: {1,59,60,61,120,190,249}) {
    memset(line,'X',n);
    line[n]=0;
    auto at=Serial.used;
    reportLine("%s",line);
    assert(!reportShort && Serial.used==at+n && !memcmp(Serial.bytes+at,line,n));
  }
  assert(waits==Serial.calls);
  Serial.fail=Serial.calls+2;
  reportLine("%s",line);
  assert(reportShort && Serial.calls==Serial.fail);
  reportLine("END r20 rows=231\n");
  assert(Serial.calls==Serial.fail);
  puts("PASS exact report bytes, capped chunks, short write blocks END");
}

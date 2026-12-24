#pragma once
// Observation only. No new command, ISR work, display update or control input.
// Sample cumulative counts so a dropped USB line need not lose the totals.
extern "C" __attribute__((noinline,noclone)) void r7c_watch() {
  static int64_t due=0;
  if(active || locked || fault) return;
  const auto now=esp_timer_get_time();
  if(now<due) return;
  due=now+500000;
  if(!Serial || Serial.availableForWrite()<240) return;
  // Repeat the reset record so a late USB listener can identify this boot.
  static int64_t reportAt=0;
  if(now>=reportAt && Serial.availableForWrite()>=240) {
    reportAt=now+5000000;
    Serial.printf("r8r POWER reset=%u priorBoost=%u\n",resetCause,priorBoost);
  }
  portENTER_CRITICAL(&mux);
  const bool ok=startup.watching && !startup.closed && !fault;
  const unsigned state=recent.state(esp_timer_get_time());
  const auto good=recent.last,progress=recent.progress;
  const auto stamp=esp_timer_get_time();
  const auto events=startup.events,rx=startup.frames,cbb=startup.cbb;
  const auto fast=startup.fastSame,changes=cadence[0].changed,near=cadence[0].near10;
  const auto lastFault=startup.last,lastTarget=startup.previous;
  portEXIT_CRITICAL(&mux);
  if(!ok) return;
  Serial.printf("r8r WATCH us=%llu state=%u events=%u rx=%u cbb=%u fast=%u changed=%u near10=%u err_us=%llu cbb_us=%llu link_us=%llu progress_us=%llu\n",
                (unsigned long long)stamp,state,events,rx,cbb,fast,changes,near,
                (unsigned long long)lastFault,(unsigned long long)lastTarget,
                (unsigned long long)good,(unsigned long long)progress);
}

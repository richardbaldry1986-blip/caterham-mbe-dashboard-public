// CDC is advisory until qualified. Only the foreground checks this.
// No flush, reconnect, command replay or clock restart. CAN and USB ISRs
// remain enabled. The HAL calls cancelled() outside its issue lock.
static bool stopInput() {
  for(int i=0;i<8 && Serial.available();++i) {
    const int c=Serial.read();
    if(c!='\r' && c!='\n') return true;
  }
  return Serial.available()>0;
}
static __attribute__((noinline,noclone)) bool qualifyUsb(bool watchStop) {
  // HWCDC clears connected on a single false SOF watchdog reading.
  // Later queries enable IN_EMPTY for a fresh host transaction.
  const int64_t start=esp_timer_get_time();
  int64_t good=0;
  ++usbDips;
  usbLastPair=run.valid;
  usbLastPhase=run.phase;
  for(;;) {
    if(watchStop && stopInput()) return blocked("USB STOP");
    const bool link=bool(Serial);
    const int64_t now=esp_timer_get_time();
    const auto age=now-start;
    if(age>usbLongest) usbLongest=uint32_t(age);
    if(age<0 || age>=20000) return blocked("USB LOST");
    if(!link) good=0;
    else if(!good) good=now;
    else if(now-good>=1000) {
      ++usbRecovered;
      return true;
    }
    esp_rom_delay_us(200);
  }
}
static bool cancelled() {
  if(!Serial && !qualifyUsb(true)) return true;
  return stopInput();
}

// Terminal report only, after CAN retirement. Limit the amount handed to
// the USB FIFO at once. Never replay bytes of uncertain delivery.
static bool reportShort=false;
static void reportLine(const char* format,...) {
  if(reportShort) return;
  char line[320];
  va_list args;
  va_start(args,format);
  int n=vsnprintf(line,sizeof line,format,args);
  va_end(args);
  if(n<0 || n>=int(sizeof line)) { reportShort=true; return; }
  for(int pos=0;pos<n;) {
    const int size=n-pos>60?60:n-pos;
    delay(2);
    if(Serial.write((const uint8_t*)line+pos,size)!=size) { reportShort=true; return; }
    pos+=size;
  }
}

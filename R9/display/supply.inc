// Preserve PM1 read retries, source exclusivity and both voltage limits.
// Record only completed reads. An unavailable measurement is not zero volts.
static const char* supplyIssue=nullptr;
static int supplyInput=-1,supplyOutput=-1,supplyFlags=-1,supplyConfig=-1;
static bool supplyFailed(const char* why) { supplyIssue=why; return false; }
static bool inputOK() {
  uint8_t flags=0;
  supplyInput=supplyOutput=supplyFlags=supplyConfig=-1;
  if(!getPM(4,&flags,1)) return supplyFailed("SOURCE_READ");
  supplyFlags=flags;
  if((flags&3)!=1) return supplyFailed("SOURCE");
  if(!readMV(0x24,vin)) return supplyFailed("VIN_READ");
  supplyInput=vin;
  return (vin>=4500 && vin<=5500) || supplyFailed("VIN_RANGE");
}
static __attribute__((noinline,noclone)) bool powered() {
  uint8_t cfg=0;
  if(!inputOK()) return false;
  if(!getPM(powerReg,&cfg,1)) return supplyFailed("BOOST_READ");
  supplyConfig=cfg;
  if(!(cfg&boost)) return supplyFailed("BOOST_OFF");
  if(!readMV(0x26,rail)) return supplyFailed("RAIL_READ");
  supplyOutput=rail;
  return (rail>=4500 && rail<=5500) || supplyFailed("RAIL_RANGE");
}

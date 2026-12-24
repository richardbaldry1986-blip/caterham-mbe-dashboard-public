#pragma once
constexpr int portPM = LP_I2C_NUM_0, pm = 0x6e, hz = 100000;
constexpr uint8_t powerReg = 6, boost = 8;
static bool getPM(uint8_t reg, uint8_t *out, uint8_t count) {
  for (int i=0; i<3; ++i) {
    if (lgfx::i2c::transactionWriteRead(portPM,pm,&reg,1,out,count,hz).has_value()) return true;
    delay(10);
  }
  return false;
}
static bool setRail(bool on) {
  uint8_t cfg=0, check=0;
  if (!getPM(powerReg,&cfg,1)) return false;
  uint8_t pair[2]={powerReg, uint8_t(on ? cfg|boost : cfg&~boost)};
  if (cfg!=pair[1] && !lgfx::i2c::transactionWrite(portPM,pm,pair,2,hz).has_value()) return false;
  return getPM(powerReg,&check,1) && check==pair[1];
}
static bool readMV(uint8_t reg, unsigned &mv) {
  uint8_t data[2];
  if (!getPM(reg,data,2)) return false;
  mv=unsigned(data[0])+256U*data[1];
  return true;
}
static unsigned vin=0, rail=0;
static bool inputOK() {
  uint8_t flags=0;
  // PM1 source bitmap. Require VIN and block a second external input.
  return getPM(4,&flags,1) && (flags&3)==1 &&
         readMV(0x24,vin) && vin>=4500 && vin<=5500;
}
static bool powered() {
  uint8_t cfg=0;
  return inputOK() && getPM(powerReg,&cfg,1) && (cfg&boost) &&
         readMV(0x26,rail) && rail>=4500 && rail<=5500;
}

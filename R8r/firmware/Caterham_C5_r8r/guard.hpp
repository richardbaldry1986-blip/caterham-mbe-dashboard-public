#pragma once
#if !defined(ARDUINO_M5STACK_TOUGHC5)
#error Select the M5Stack ToughC5 board
#endif
#include "esp_system.h"

// Arduino invokes this hook before setup(). Do not drive the port before
// confirming the board. Keep the pad as an input and preload a high latch.
static bool earlyTxOK=false;
static unsigned resetCause=0,priorBoost=2; // 2 = not yet sampled
extern "C" void initVariant() {
  earlyTxOK=false;
  gpio_config_t pin{};
  pin.pin_bit_mask=1ULL<<6;
  pin.mode=GPIO_MODE_INPUT;
  pin.pull_up_en=GPIO_PULLUP_ENABLE;
  pin.pull_down_en=GPIO_PULLDOWN_DISABLE;
  pin.intr_type=GPIO_INTR_DISABLE;
  earlyTxOK=gpio_config(&pin)==ESP_OK && !(GPIO.enable.val&64) &&
            gpio_set_level(GPIO_NUM_6,1)==ESP_OK && (GPIO.out.val&64);
  resetCause=unsigned(esp_reset_reason());
}
static bool txParked() {
  return GPIO.func_out_sel_cfg[6].out_sel==SIG_GPIO_OUT_IDX &&
    !GPIO.func_out_sel_cfg[6].out_inv_sel &&
    (GPIO.enable.val&64) && (GPIO.out.val&64);
}

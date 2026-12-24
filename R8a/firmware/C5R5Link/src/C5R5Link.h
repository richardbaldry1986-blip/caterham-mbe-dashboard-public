#pragma once
// Only used by the r5 sketch. library.properties supplies the linker option.
#include "esp_idf_version.h"
#if !CONFIG_IDF_TARGET_ESP32C5 || ESP_IDF_VERSION != ESP_IDF_VERSION_VAL(5,5,4)
#error C5R5Link requires ESP32-C5 and ESP-IDF 5.5.4
#endif

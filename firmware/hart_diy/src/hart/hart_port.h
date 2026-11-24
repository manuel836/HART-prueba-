// hart_port.h — Macros de portabilidad (ESP32 / PC).
// El núcleo HART compila igual en el ESP32 (Arduino-ESP32 3.x) y en la PC
// (g++), para poder probarlo sin hardware.
#pragma once
#include <stdint.h>
#include <stddef.h>

#if defined(ARDUINO_ARCH_ESP32) || defined(ESP_PLATFORM)
  #include "esp_attr.h"
  #define HART_IRAM IRAM_ATTR   // código llamado desde ISR
  #define HART_DRAM DRAM_ATTR   // datos leídos desde ISR (no en flash)
#else
  #define HART_IRAM
  #define HART_DRAM
#endif
// Funciones pequeñas llamadas desde la ISR: forzar inline para que no queden en flash
#define HART_FORCE_INLINE inline __attribute__((always_inline))

#define HART_CORE_VERSION "0.2.0"

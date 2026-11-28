// board_esp32.h — Adaptadores sencillos del ESP32 (S6) para las interfaces de src/hal/:
// BoardIO (relevador, DIP ESCRITURA, LED), Clock (millis) y Console (Serial).
// Solo se compila en el ESP32 (arduino-cli); la PC usa los dobles de tests/ y sim/.
#pragma once
#if defined(ARDUINO_ARCH_ESP32)
#include <Arduino.h>
#include "../../config.h"
#include "../hal/board_io.h"
#include "../hal/clock.h"
#include "../hal/console.h"

namespace esp32hw {

// LO PRIMERO del setup(), antes que cualquier otra cosa (CLAUDE.md §2.4, §2.5, §6.6):
// GPIO19 (relevador K1) y GPIO33 (TX_EN) como salidas en BAJO: sin 24 V en bornes y con el
// switch de TX abierto.
void safe_outputs_now();

class BoardEsp32 : public hal::BoardIO {
public:
  void begin();                              // GPIO18 con INPUT_PULLUP (además de R21) y el LED
  void set_relay(bool on) override;          // solo la llama hart::LoopPower (vía App)
  bool write_enable_level() override;        // true = ALTO = DIP ESCRITURA en OFF
  void set_led(bool on) override;
};

class ClockEsp32 : public hal::Clock {
public:
  uint32_t now_ms() override { return (uint32_t)millis(); }
};

// Serial (USB) a 115 200: la misma CLI que la placa virtual
class ConsoleSerial : public hal::Console {
public:
  void begin(uint32_t baud) { Serial.begin(baud); }
  void write(const char* s) override { Serial.print(s); }
  int read_char() override { return Serial.available() > 0 ? Serial.read() : -1; }
};

}  // namespace esp32hw
#endif

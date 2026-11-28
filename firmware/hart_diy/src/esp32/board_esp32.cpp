// board_esp32.cpp — ver board_esp32.h
#if defined(ARDUINO_ARCH_ESP32)
#include "board_esp32.h"

namespace esp32hw {

void safe_outputs_now() {
  // digitalWrite antes de pinMode: el latch de salida queda en bajo y el pin nunca sube
  digitalWrite(PIN_RELAY, LOW);
  pinMode(PIN_RELAY, OUTPUT);
  digitalWrite(PIN_RELAY, LOW);
  digitalWrite(PIN_HART_TX_EN, LOW);
  pinMode(PIN_HART_TX_EN, OUTPUT);
  digitalWrite(PIN_HART_TX_EN, LOW);
}

void BoardEsp32::begin() {
  pinMode(PIN_WRITE_ENABLE, INPUT_PULLUP);
  pinMode(PIN_LED_STATUS, OUTPUT);
  digitalWrite(PIN_LED_STATUS, LOW);
}

void BoardEsp32::set_relay(bool on) { digitalWrite(PIN_RELAY, on ? HIGH : LOW); }

bool BoardEsp32::write_enable_level() { return digitalRead(PIN_WRITE_ENABLE) == HIGH; }

void BoardEsp32::set_led(bool on) { digitalWrite(PIN_LED_STATUS, on ? HIGH : LOW); }

}  // namespace esp32hw
#endif

// hart_diy.ino — Comunicador HART DIY v2 "todo en uno" (ESP32 DevKit V1 en la placa de hardware/).
//
// S6: arma la MISMA App que la placa virtual (sim/) sobre los drivers del ESP32 de src/esp32/:
//   - setup(): K1 y TX_EN en bajo antes que nada, Serial a 115 200, NVS, ADS1115, autoprueba
//     del núcleo en memoria, ADC continuo (~1 s midiendo su tasa real), la App y el WiFi;
//   - la App corre en una tarea del core 0; la recepción HART en el core 1 (firmware_esp32.h).
// Comandos por el monitor serie: los mismos de la placa virtual ('help'), más 'esp'.
// Ruta A: solo se compila (arduino-cli compile --fqbn esp32:esp32:esp32 firmware/hart_diy).
#include <Arduino.h>
#include "config.h"
#include "src/hart/hart_port.h"

#if defined(ARDUINO_ARCH_ESP32)
#include "src/esp32/firmware_esp32.h"

void setup() { hart_diy::setup(); }
void loop() { hart_diy::loop(); }

#else
// En la PC (tests/sketch_check, con el Arduino.h falso): la autoprueba del núcleo y las
// macros de Arduino sobre el núcleo. Los drivers del ESP32 solo los compila arduino-cli.
#include "src/app/core_selftest.h"

struct SketchSerialConsole : hal::Console {
  void write(const char* s) override { Serial.print(s); }
  int read_char() override { return -1; }
};
static bool g_core_ok = false;

void setup() {
  SketchSerialConsole con;
  con.printf("\nComunicador HART DIY - nucleo v%s - autoprueba en la PC\n", HART_CORE_VERSION);
  g_core_ok = app::core_selftest(con, []() -> uint32_t { return (uint32_t)micros(); }).ok;
}
void loop() {}
#endif

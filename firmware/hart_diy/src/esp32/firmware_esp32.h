// firmware_esp32.h — Arma en el ESP32 la MISMA App que la placa virtual (sim/placa_virtual.cpp,
// struct Firmware) sobre los adaptadores de src/esp32/ (S6). Arquitectura (CLAUDE.md §5, §6.7):
//
//   core 1   hart_rx (prioridad alta): ADC continuo -> FskRx -> cola de bytes
//            ISR del GPTimer (IRAM): FskTx -> DAC1
//   core 0   tarea "app": App::tick() (CLI, HartMaster, medición, LoopPower, escritura con
//            candados, FixedCurrentWatchdog) + WebServer -> app::Api, cada 1 ms
//            tarea "trabajador" (solo durante una prueba de lazo o un ajuste 4-20 mA)
//            WiFi (la pila de IDF)
//
// setup() del sketch: hart_diy::setup(); loop(): hart_diy::loop() (borra la loopTask).
#pragma once
#if defined(ARDUINO_ARCH_ESP32)

namespace hart_diy {

void setup();
void loop();

}  // namespace hart_diy
#endif

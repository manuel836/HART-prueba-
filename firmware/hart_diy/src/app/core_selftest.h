// core_selftest.h — Autoprueba del núcleo en memoria (lo que antes era el sketch de humo):
// arma una trama de cmd 0, la modula con FskTx, la pasa como un "ADC" de 12 bits al FskRx y
// la decodifica; mide cuánto CPU usa el demodulador por muestra (presupuesto: 26 µs a
// 38.4 kHz). NO toca el lazo. La corre el ESP32 al arrancar (H1: el núcleo funciona en ESE
// chip) y la PC en tests/sketch_check.
#pragma once
#include <stdint.h>
#include "../hal/console.h"

namespace app {

struct CoreSelftest {
  bool ok = false;            // se decodificó exactamente la trama enviada
  uint32_t samples = 0;
  uint32_t dsp_us = 0;        // tiempo total de FskRx::push
};

// micros_fn: reloj en µs (Arduino micros()); puede ser nullptr (sin medir el tiempo)
CoreSelftest core_selftest(hal::Console& con, uint32_t (*micros_fn)());

}  // namespace app

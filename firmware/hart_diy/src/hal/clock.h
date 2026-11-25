// clock.h — Reloj en milisegundos. ESP32: millis(). Placa virtual: reloj virtual
// (tiempo real o acelerado). Todo el código de src/app/ toma el tiempo de aquí.
#pragma once
#include <stdint.h>

namespace hal {

struct Clock {
  virtual ~Clock() {}
  virtual uint32_t now_ms() = 0;   // da la vuelta cada ~49 días: compara con (uint32_t)(a - b)
};

}  // namespace hal

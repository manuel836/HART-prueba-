// meas_io.h — Interfaz de la medición: cuentas crudas del ADS1115.
//
//   SHUNT    = AIN0 − AIN1: shunt R23 de 10 Ω (PGA ±0.256 V). Positivo con la corriente
//              entrando por LAZO+ en modo ALIMENTAR (o por JP2 en 4 HILOS).
//   TERMINAL = AIN2 − AIN3: divisores 4.7 MΩ/100 kΩ de LAZO− (AIN2) y LAZO+ (AIN3)
//              (PGA ±2.048 V). OJO: sale NEGATIVO con LAZO+ arriba; el signo lo
//              invierte app::Meas (V_bornes = −(AIN2−AIN3)·48).
//
// ESP32: Wire a 0x48, single-shot a 128 SPS. Placa virtual: modelo del lazo con errores.
#pragma once
#include <stdint.h>

namespace hal {

enum class MeasChannel : uint8_t { SHUNT = 0, TERMINAL = 1 };
enum class MeasStatus : uint8_t { BUSY, READY, FAILED };

struct MeasIO {
  virtual ~MeasIO() {}
  // Inicia una conversión single-shot del canal (no bloquea; tarda 1/128 s).
  // false = el ADS1115 no respondió.
  virtual bool start(MeasChannel ch) = 0;
  // Resultado de la última conversión iniciada: BUSY si aún no termina,
  // READY con las cuentas crudas con signo, FAILED si el ADS1115 no respondió.
  virtual MeasStatus fetch(int16_t& counts) = 0;
};

}  // namespace hal

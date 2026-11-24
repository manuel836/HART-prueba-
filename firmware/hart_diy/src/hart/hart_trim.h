// hart_trim.h — Ajuste asistido de la salida 4-20 mA (cmd 40 + 45 + 46) y prueba de lazo.
//
// Procedimiento (HCF_SPEC-151, "Loop Current Trim"):
//   1. cmd 40 -> 4 mA fijos; medir la corriente REAL; cmd 45 con lo medido.
//   2. cmd 40 -> 20 mA fijos; medir; cmd 46 con lo medido.
//   3. Verificar 4 mA otra vez y SIEMPRE salir de corriente fija (cmd 40 con 0).
// La medición real la da la placa (ADS1115 + shunt, modo ALIMENTAR) o el usuario
// teclea la lectura de su multímetro patrón (modo LAZO). Solo es tan exacto como esa
// medición: calibra primero la medición de mA de la placa.
#pragma once
#include "hart_write.h"
#include "hart_link.h"

namespace hart {

struct TrimIO {
  virtual ~TrimIO() {}
  // Manda una petición YA AUTORIZADA por WriteGuard y devuelve la respuesta.
  virtual bool transact(const WriteRequest& req, Frame& resp) = 0;
  // Corriente real del lazo en mA (placa o multímetro patrón).
  virtual bool measure_ma(float& ma) = 0;
  virtual void wait_ms(uint32_t ms) = 0;
  virtual void report(const char* msg) { (void)msg; }
};

struct TrimOptions {
  float    tol_ma = 0.002f;      // tolerancia aceptada en cada punto
  uint8_t  max_iter = 3;         // intentos de ajuste por punto
  uint32_t settle_ms = 1500;     // espera tras fijar/ajustar antes de medir
};

struct TrimResult {
  bool ok = false;
  float zero_before = 0, zero_after = 0, gain_before = 0, gain_after = 0;
  const char* error = nullptr;
  uint8_t last_cmd = 0, last_rc = 0;
};

TrimResult run_current_trim(TrimIO& io, const TrimOptions& opt = TrimOptions());

// Prueba de lazo: fija cada punto (cmd 40), mide y al final sale de corriente fija.
struct LoopCheckPoint { float set_ma = 0, measured_ma = 0; bool ok = false; };
bool run_loop_check(TrimIO& io, const float* points, uint8_t n, LoopCheckPoint* out,
                    uint32_t settle_ms = 1500);

}  // namespace hart

// loop_power.h — Modos de conexión al lazo y alimentación de 24 V con enclavamiento.
//
//   LAZO      : relevador K1 abierto. La placa solo "escucha/habla" en paralelo con un
//               lazo que ya tiene fuente y resistencia (DCS/PLC). Sin camino de DC.
//   ALIMENTAR : relevador K1 cerrado. LAZO+ recibe 24 V (elevador interno o FUENTE EXT,
//               el que sea mayor, por el limitador de ~31 mA) A TRAVÉS de la resistencia
//               HART de 240 Ω, y LAZO- regresa por el shunt de 10 Ω.
//   4 HILOS   : K1 abierto + JP2. Un transmisor con salida activa empuja su corriente
//               por LAZO+ -> 240 Ω -> shunt -> COM. Se mide la corriente; no se alimenta.
//
// Enclavamientos (además del interruptor físico ARMAR 24V, que corta la bobina):
//   * Si con K1 abierto ya circula corriente por el shunt (transmisor de 4 hilos con
//     JP2), no se alimenta: K1 + JP2 pondrían el limitador en corto. Se revisa PRIMERO:
//     esa corriente también deja I × 250 Ω en bornes (3 V a 12 mA) y el mensaje correcto
//     es el de JP2, no el de lazo vivo.
//   * Antes de cerrar K1 se mide el voltaje en bornes. Si hay más de live_v, hay un
//     lazo energizado conectado: NO se alimenta (inyectar corriente en un lazo vivo
//     altera lo que ve el DCS y puede disparar el proceso).
//   * Sin medición (ADS1115 ausente o fallando) no se alimenta.
//   * Sobrecorriente sostenida -> se abre K1 (el limitador de hardware ya acota a ~31 mA).
#pragma once
#include "hart_port.h"
#include "hart_write_guard.h"   // LoopMode

namespace hart {

struct LoopMeasurement {
  bool  ok = false;
  float terminal_v = 0;    // V(LAZO+) - V(LAZO-) = -(AIN2-AIN3)*48 (divisores 4.7M/100k)
  float loop_ma = 0;       // corriente por el shunt de 10 Ω (AIN0-AIN1); 0 en modo LAZO
};

struct LoopPowerIO {
  virtual ~LoopPowerIO() {}
  virtual void set_relay(bool on) = 0;
  virtual bool measure(LoopMeasurement& m) = 0;
};

enum class LoopEvent : uint8_t {
  NONE = 0, POWER_ON, POWER_OFF, LIVE_LOOP_DETECTED, NO_SUPPLY_OR_NOT_ARMED,
  OVERCURRENT, LOW_TERMINAL_VOLTAGE, OPEN_CIRCUIT, MEAS_FAIL, ACTIVE_SOURCE_DETECTED,
};
const char* loop_event_text(LoopEvent e);

class LoopPower {
public:
  struct Config {
    float    live_v = 2.0f;          // con K1 abierto, más de esto en bornes = lazo vivo
    float    live_ma = 1.0f;         // con K1 abierto, más de esto en el shunt = fuente activa
    float    overcurrent_ma = 24.5f; // arriba de esto durante overcurrent_ms -> abrir K1
    uint32_t overcurrent_ms = 500;
    float    open_ma = 0.5f;         // menos que esto con K1 cerrado = nada conectado
    float    min_terminal_v = 10.0f; // aviso: el transmisor puede no tener voltaje suficiente
    uint32_t settle_ms = 300;
  };
  explicit LoopPower(LoopPowerIO& io) : io_(io) {}
  LoopPower(LoopPowerIO& io, const Config& c) : io_(io), cfg_(c) {}

  LoopEvent request_power(uint32_t now);   // LAZO -> ALIMENTAR (con enclavamiento)
  LoopEvent request_parallel();             // -> LAZO (abre K1)
  LoopEvent poll(uint32_t now);             // llamar cada ~100 ms
  LoopMode  mode() const { return st_ == St::OFF ? LoopMode::LAZO : LoopMode::ALIMENTAR; }
  bool      powered() const { return st_ != St::OFF; }
  bool      settling() const { return st_ == St::STARTING; }   // K1 recién cerrado, verificando
  const LoopMeasurement& last() const { return m_; }

private:
  enum class St : uint8_t { OFF, STARTING, ON };
  LoopEvent off(LoopEvent why) { io_.set_relay(false); st_ = St::OFF; over_ = false; return why; }
  LoopPowerIO& io_;
  Config cfg_;
  St st_ = St::OFF;
  LoopMeasurement m_;
  uint32_t t_on_ = 0, t_over_ = 0;
  bool over_ = false, warned_open_ = false, warned_low_ = false;
};

// ------------------------------------------- escalas del ADS1115 (portables)
struct MeasCal {
  float shunt_ohm = 10.0f;    // R23
  float divider = 48.0f;      // (4.7 MΩ + 100 kΩ) / 100 kΩ
  float ma_gain = 1.0f, ma_offset = 0.0f;   // calibración de 2 puntos contra un patrón
  float v_gain = 1.0f,  v_offset = 0.0f;
};
// fsr_v: 6.144, 4.096, 2.048, 1.024, 0.512 o 0.256 (PGA del ADS1115)
float ads_counts_to_volts(int16_t counts, float fsr_v);
float shunt_counts_to_ma(int16_t counts, float fsr_v, const MeasCal& c);
float terminal_counts_to_v(int16_t counts, float fsr_v, const MeasCal& c);
// Calcula gain/offset a partir de dos lecturas crudas y sus valores patrón
bool  two_point_cal(float raw1, float ref1, float raw2, float ref2, float& gain, float& offset);

}  // namespace hart

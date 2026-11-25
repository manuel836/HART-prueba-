// meas.h — mA del lazo y V en bornes con el ADS1115 (a través de hal::MeasIO).
//
// Alterna conversiones single-shot de 128 SPS: AIN0−AIN1 (shunt) y AIN2−AIN3 (bornes),
// sin bloquear (llamar tick() seguido). Cada canal lleva un promedio móvil de 4 lecturas
// y se convierte con hart::shunt_counts_to_ma() / hart::terminal_counts_to_v().
//
// Signo del voltaje: AIN2 = LAZO−, AIN3 = LAZO+, así que AIN2−AIN3 sale negativo con
// LAZO+ arriba. Se invierte ANTES de convertir: V_bornes = −(AIN2−AIN3)·48, y la
// calibración de 2 puntos se aplica ya sobre el voltaje con el signo correcto.
//
// Si el ADS1115 no responde o deja de actualizar, ok() es false: hart::LoopPower no
// alimenta y abre K1 si estaba alimentando.
#pragma once
#include "../hal/meas_io.h"
#include "../hart/loop_power.h"

namespace app {

class Meas {
public:
  struct Config {
    float    fsr_ma_v   = 0.256f;  // PGA del canal del shunt (AIN0−AIN1)
    float    fsr_v_v    = 2.048f;  // PGA del canal de bornes (AIN2−AIN3)
    uint32_t conv_ms    = 8;       // 128 SPS -> 7.8 ms por conversión
    uint32_t timeout_ms = 50;      // conversión que no termina -> ADS1115 en falla
    uint32_t retry_ms   = 100;     // espera antes de reintentar tras una falla
    uint32_t stale_ms   = 300;     // una lectura más vieja que esto ya no cuenta
  };
  static const int AVG_N = 4;      // promedio móvil de 4 lecturas por canal

  explicit Meas(hal::MeasIO& io) : io_(io) {}
  Meas(hal::MeasIO& io, const Config& c) : io_(io), cfg_(c) {}

  void tick(uint32_t now);         // llamar seguido (cada 1–5 ms); nunca bloquea

  void set_cal(const hart::MeasCal& c) { cal_ = c; }
  const hart::MeasCal& cal() const { return cal_; }
  const Config& config() const { return cfg_; }

  bool ok() const;                              // los 2 canales llenos y recientes
  bool get(hart::LoopMeasurement& m) const;     // calibrada (la que usa LoopPower)
  float raw_ma() const;                         // promedio SIN calibrar (para cal ma)
  float raw_v() const;                          // promedio SIN calibrar (para cal v)

  // Lectura individual más reciente de cada canal (para promediar más en la calibración)
  uint32_t seq(hal::MeasChannel ch) const { return seq_[idx_(ch)]; }
  float    last_raw(hal::MeasChannel ch) const;    // en mA o V, sin calibrar
  int16_t  last_counts(hal::MeasChannel ch) const { return last_[idx_(ch)]; }
  uint32_t failures() const { return failures_; }

private:
  static int idx_(hal::MeasChannel ch) { return ch == hal::MeasChannel::SHUNT ? 0 : 1; }
  float units_(int i, int16_t counts, const hart::MeasCal& c) const;
  float avg_(int i, const hart::MeasCal& c) const;
  hart::MeasCal raw_cal_() const;
  void store_(int i, int16_t counts, uint32_t now);
  void fail_(uint32_t now);

  enum class St : uint8_t { IDLE, CONVERTING, WAIT };
  hal::MeasIO& io_;
  Config cfg_;
  hart::MeasCal cal_;
  St st_ = St::IDLE;
  hal::MeasChannel ch_ = hal::MeasChannel::SHUNT;
  uint32_t now_ = 0, t_start_ = 0, t_fail_ = 0;
  int16_t  buf_[2][AVG_N] = {};
  uint8_t  n_[2] = {0, 0}, pos_[2] = {0, 0};
  uint32_t t_ok_[2] = {0, 0}, seq_[2] = {0, 0}, failures_ = 0;
  int16_t  last_[2] = {0, 0};
};

}  // namespace app

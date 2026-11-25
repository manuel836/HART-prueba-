// meas.cpp — ver meas.h
#include "meas.h"

namespace app {

// −(AIN2−AIN3) sin desbordar con −32768
static inline int16_t negate_sat(int16_t c) { return c == -32768 ? (int16_t)32767 : (int16_t)-c; }

float Meas::units_(int i, int16_t counts, const hart::MeasCal& c) const {
  if (i == 0) return hart::shunt_counts_to_ma(counts, cfg_.fsr_ma_v, c);
  return hart::terminal_counts_to_v(negate_sat(counts), cfg_.fsr_v_v, c);
}

hart::MeasCal Meas::raw_cal_() const {
  hart::MeasCal r;               // ganancia 1, offset 0
  r.shunt_ohm = cal_.shunt_ohm;
  r.divider = cal_.divider;
  return r;
}

float Meas::avg_(int i, const hart::MeasCal& c) const {
  if (n_[i] == 0) return 0.0f;
  // La conversión es lineal: el promedio de las lecturas convertidas = la conversión del promedio
  float s = 0.0f;
  for (int k = 0; k < n_[i]; k++) s += units_(i, buf_[i][k], c);
  return s / (float)n_[i];
}

void Meas::store_(int i, int16_t counts, uint32_t now) {
  buf_[i][pos_[i]] = counts;
  pos_[i] = (uint8_t)((pos_[i] + 1) % AVG_N);
  if (n_[i] < AVG_N) n_[i]++;
  t_ok_[i] = now;
  last_[i] = counts;
  seq_[i]++;
}

void Meas::fail_(uint32_t now) {
  n_[0] = n_[1] = 0;             // se descarta el promedio: hay que volver a llenarlo
  pos_[0] = pos_[1] = 0;
  failures_++;
  st_ = St::WAIT;
  t_fail_ = now;
  ch_ = hal::MeasChannel::SHUNT;
}

void Meas::tick(uint32_t now) {
  now_ = now;
  // A lo más: terminar una conversión y arrancar la siguiente en la misma llamada.
  for (int step = 0; step < 2; step++) {
    switch (st_) {
      case St::IDLE:
        if (!io_.start(ch_)) { fail_(now); return; }
        st_ = St::CONVERTING;
        t_start_ = now;
        return;
      case St::CONVERTING: {
        uint32_t dt = (uint32_t)(now - t_start_);
        if (dt < cfg_.conv_ms) return;
        int16_t c = 0;
        hal::MeasStatus s = io_.fetch(c);
        if (s == hal::MeasStatus::BUSY) {
          if (dt > cfg_.timeout_ms) fail_(now);
          return;
        }
        if (s != hal::MeasStatus::READY) { fail_(now); return; }
        store_(idx_(ch_), c, now);
        ch_ = (ch_ == hal::MeasChannel::SHUNT) ? hal::MeasChannel::TERMINAL : hal::MeasChannel::SHUNT;
        st_ = St::IDLE;
        break;
      }
      case St::WAIT:
        if ((uint32_t)(now - t_fail_) < cfg_.retry_ms) return;
        st_ = St::IDLE;
        break;
    }
  }
}

bool Meas::ok() const {
  for (int i = 0; i < 2; i++) {
    if (n_[i] < AVG_N) return false;
    if ((uint32_t)(now_ - t_ok_[i]) > cfg_.stale_ms) return false;
  }
  return true;
}

bool Meas::get(hart::LoopMeasurement& m) const {
  m.ok = ok();
  if (!m.ok) { m.loop_ma = 0; m.terminal_v = 0; return false; }
  m.loop_ma = avg_(0, cal_);
  m.terminal_v = avg_(1, cal_);
  return true;
}

float Meas::raw_ma() const { return avg_(0, raw_cal_()); }
float Meas::raw_v() const { return avg_(1, raw_cal_()); }

float Meas::last_raw(hal::MeasChannel ch) const {
  int i = idx_(ch);
  return units_(i, last_[i], raw_cal_());
}

}  // namespace app

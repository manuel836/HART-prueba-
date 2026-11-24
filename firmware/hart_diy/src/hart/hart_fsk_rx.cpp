// hart_fsk_rx.cpp — ver hart_fsk_rx.h
#include "hart_fsk_rx.h"
#include <math.h>

namespace hart {

static const float kPi = 3.14159265358979f;

bool FskRx::configure(const Config& c) {
  cfg_ = c;
  if (cfg_.decim < 1) return false;
  float fs = cfg_.fs_in_hz / cfg_.decim;
  nb_ = fs / cfg_.baud;
  N_ = (int)lroundf(nb_);
  if (N_ < 4 || N_ > MAX_N) return false;
  if (cfg_.f_space_hz >= fs / 2) return false;
  // Taps ordenados de la muestra más vieja (j=0) a la más nueva (j=N-1)
  for (int j = 0; j < N_; j++) {
    int k = N_ - 1 - j;                      // "edad" de la muestra
    float w1 = 2 * kPi * cfg_.f_mark_hz / fs, w2 = 2 * kPi * cfg_.f_space_hz / fs;
    c1_[j] = cosf(w1 * k); s1_[j] = sinf(w1 * k);
    c2_[j] = cosf(w2 * k); s2_[j] = sinf(w2 * k);
  }
  // Pasa-altas Butterworth 2º orden (bilineal con pre-warping)
  float K = tanf(kPi * cfg_.hp_fc_hz / fs);
  float r2 = 1.41421356f;
  float norm = 1.0f / (1.0f + r2 * K + K * K);
  b0_ = norm; b1_ = -2.0f * norm; b2_ = norm;
  a1_ = 2.0f * (K * K - 1.0f) * norm;
  a2_ = (1.0f - r2 * K + K * K) * norm;
  reset();
  return true;
}

void FskRx::set_callbacks(ByteFn on_byte, CarrierFn on_carrier, void* ctx) {
  on_byte_ = on_byte; on_carrier_ = on_carrier; ctx_ = ctx;
}

void FskRx::reset() {
  for (int i = 0; i < 2 * MAX_N; i++) buf_[i] = 0;
  bi_ = 0; hp_init_ = false; x1_ = x2_ = y1_ = y2_ = 0;
  acc_ = 0; acc_n_ = 0; m_prev_ = 0; amp_s_ = 0;
  cd_ = false; cd_cnt_ = 0; st_ = HUNT; armed_ = false;
  until_ = 0; bitk_ = 0; bits_ = 0;
}

float FskRx::hpf_(float x) {
  if (!hp_init_) { x1_ = x2_ = x; y1_ = y2_ = 0; hp_init_ = true; }   // sin transitorio al arrancar
  float y = b0_ * x + b1_ * x1_ + b2_ * x2_ - a1_ * y1_ - a2_ * y2_;
  x2_ = x1_; x1_ = x; y2_ = y1_; y1_ = y;
  return y;
}

void FskRx::push(const uint16_t* x, size_t n) {
  for (size_t i = 0; i < n; i++) push((float)x[i]);
}

void FskRx::push(float x) {
  acc_ += x;
  if (++acc_n_ < cfg_.decim) return;
  float xd = acc_ / cfg_.decim;
  acc_ = 0; acc_n_ = 0;
  process_(hpf_(xd));
}

void FskRx::process_(float y) {
  // Buffer circular duplicado: la ventana (viejo->nuevo) es contigua en buf_[bi_ .. bi_+N-1]
  buf_[bi_] = y; buf_[bi_ + N_] = y;
  bi_ = (bi_ + 1) % N_;
  const float* v = &buf_[bi_];
  float i1 = 0, q1 = 0, i2 = 0, q2 = 0;
  for (int j = 0; j < N_; j++) {
    i1 += v[j] * c1_[j]; q1 += v[j] * s1_[j];
    i2 += v[j] * c2_[j]; q2 += v[j] * s2_[j];
  }
  float e1 = i1 * i1 + q1 * q1, e2 = i2 * i2 + q2 * q2;
  float m = (e1 - e2) / (e1 + e2 + 1e-9f);
  float amp = 2.0f * sqrtf(e1 + e2) / (float)N_;
  amp_s_ += (amp - amp_s_) * 0.25f;

  // --- Detección de portadora con histéresis
  if (!cd_) {
    if (amp_s_ > cfg_.cd_on) {
      if (++cd_cnt_ >= N_ / 2) {
        cd_ = true; cd_cnt_ = 0; carrier_on_count++;
        st_ = HUNT; armed_ = false;
        if (on_carrier_) on_carrier_(ctx_, true);
      }
    } else cd_cnt_ = 0;
  } else {
    if (amp_s_ < cfg_.cd_off) {
      if (++cd_cnt_ >= 2 * N_) {
        cd_ = false; cd_cnt_ = 0;
        if (st_ == RECV) { bytes_aborted++; if (on_byte_) on_byte_(ctx_, 0, RX_ABORTED); }
        st_ = HUNT; armed_ = false;
        if (on_carrier_) on_carrier_(ctx_, false);
      }
    } else cd_cnt_ = 0;
  }

  // --- UART por software
  if (cd_) {
    if (st_ == HUNT) {
      if (m > 0) armed_ = true;
      else if (armed_ && m_prev_ > 0) {             // flanco marca -> espacio = start
        float d = m_prev_ / (m_prev_ - m);           // cruce entre n-1 (0) y n (1)
        until_ = (d - 1.0f) + 0.5f * nb_;            // hasta el centro del bit 0
        st_ = RECV; bitk_ = 0; bits_ = 0;
      }
    } else {  // RECV
      until_ -= 1.0f;
      if (until_ <= 0.0f) {
        float frac = 1.0f + until_;
        float mk = m_prev_ + (m - m_prev_) * frac;   // interpolación lineal
        if (mk > 0) bits_ |= (uint16_t)(1u << bitk_);
        bitk_++;
        until_ += nb_;
        if (bitk_ == 11) {
          uint8_t val = (uint8_t)((bits_ >> 1) & 0xFF);
          uint8_t flags = 0;
          if (bits_ & 1) flags |= RX_FRAMING_ERR;                 // start debe ser 0
          uint16_t dp = (bits_ >> 1) & 0x1FF;                     // datos + paridad
          dp ^= dp >> 8; dp ^= dp >> 4; dp ^= dp >> 2; dp ^= dp >> 1;
          if (!(dp & 1)) flags |= RX_PARITY_ERR;                  // debe ser impar
          bool stop_ok = (bits_ >> 10) & 1;
          if (!stop_ok) flags |= RX_FRAMING_ERR;
          if (flags) bytes_bad++; else bytes_ok++;
          if (on_byte_) on_byte_(ctx_, val, flags);
          st_ = HUNT; armed_ = stop_ok;
        }
      }
    }
  }
  m_prev_ = m;
}

}  // namespace hart

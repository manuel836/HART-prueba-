// adc_type1.cpp — ver adc_type1.h
#include "adc_type1.h"

namespace hart {

size_t adc_type1_extract(const uint8_t* buf, size_t len, uint8_t channel, bool swap_pairs, uint16_t* out,
                         size_t max, Type1Stats* st) {
  size_t words = len / 2;
  if (st && (len & 1u)) st->odd_bytes++;
  size_t k = 0;
  for (size_t i = 0; i < words && k < max; i++) {
    size_t j = i;
    if (swap_pairs) j = (i ^ 1u) < words ? (i ^ 1u) : i;   // 1, 0, 3, 2, ... (la última sola queda igual)
    uint16_t w = (uint16_t)(buf[2 * j] | (buf[2 * j + 1] << 8));
    uint8_t ch = (uint8_t)(w >> 12);
    if (ch != channel) {
      if (st) st->other_channel++;
      continue;
    }
    out[k++] = (uint16_t)(w & 0x0FFFu);
  }
  if (st) st->samples += (uint32_t)k;
  return k;
}

void AdcRateMeter::reset(uint64_t now_us) {
  t0_ = now_us;
  count_ = 0;
  started_ = true;
  windows_ = 0;
  hz_ = 0;
}

void AdcRateMeter::add(uint32_t n, uint64_t now_us) {
  if (!started_) { reset(now_us); return; }   // la primera llamada solo marca el inicio
  count_ += n;
  uint64_t dt = now_us - t0_;
  if (dt >= window_us_) {
    hz_ = (float)((double)count_ * 1e6 / (double)dt);
    windows_++;
    t0_ = now_us;
    count_ = 0;
  }
}

bool adc_rate_plausible(float measured, float nominal, float tol) {
  if (!(measured > 0.0f) || !(nominal > 0.0f)) return false;
  float r = measured / nominal;
  return r >= 1.0f - tol && r <= 1.0f + tol;
}

}  // namespace hart

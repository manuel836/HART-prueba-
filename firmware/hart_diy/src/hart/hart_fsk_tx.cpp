// hart_fsk_tx.cpp — ver hart_fsk_tx.h
#include "hart_fsk_tx.h"

namespace hart {

// Seno de 256 puntos, amplitud 127 (en DRAM para poder leerlo desde ISR).
static const int8_t HART_DRAM kSine[256] = {
     0,    3,    6,    9,   12,   16,   19,   22,   25,   28,   31,   34,   37,   40,   43,   46,
    49,   51,   54,   57,   60,   63,   65,   68,   71,   73,   76,   78,   81,   83,   85,   88,
    90,   92,   94,   96,   98,  100,  102,  104,  106,  107,  109,  111,  112,  113,  115,  116,
   117,  118,  120,  121,  122,  122,  123,  124,  125,  125,  126,  126,  126,  127,  127,  127,
   127,  127,  127,  127,  126,  126,  126,  125,  125,  124,  123,  122,  122,  121,  120,  118,
   117,  116,  115,  113,  112,  111,  109,  107,  106,  104,  102,  100,   98,   96,   94,   92,
    90,   88,   85,   83,   81,   78,   76,   73,   71,   68,   65,   63,   60,   57,   54,   51,
    49,   46,   43,   40,   37,   34,   31,   28,   25,   22,   19,   16,   12,    9,    6,    3,
     0,   -3,   -6,   -9,  -12,  -16,  -19,  -22,  -25,  -28,  -31,  -34,  -37,  -40,  -43,  -46,
   -49,  -51,  -54,  -57,  -60,  -63,  -65,  -68,  -71,  -73,  -76,  -78,  -81,  -83,  -85,  -88,
   -90,  -92,  -94,  -96,  -98, -100, -102, -104, -106, -107, -109, -111, -112, -113, -115, -116,
  -117, -118, -120, -121, -122, -122, -123, -124, -125, -125, -126, -126, -126, -127, -127, -127,
  -127, -127, -127, -127, -126, -126, -126, -125, -125, -124, -123, -122, -122, -121, -120, -118,
  -117, -116, -115, -113, -112, -111, -109, -107, -106, -104, -102, -100,  -98,  -96,  -94,  -92,
   -90,  -88,  -85,  -83,  -81,  -78,  -76,  -73,  -71,  -68,  -65,  -63,  -60,  -57,  -54,  -51,
   -49,  -46,  -43,  -40,  -37,  -34,  -31,  -28,  -25,  -22,  -19,  -16,  -12,   -9,   -6,   -3,
};

void FskTx::configure(const Config& c) {
  cfg_ = c;
  if (cfg_.fs_hz < 4u * cfg_.f_space_hz) cfg_.fs_hz = 4u * cfg_.f_space_hz;  // mínimo razonable
  if (cfg_.amplitude > 127) cfg_.amplitude = 127;
  inc_mark_  = (uint32_t)((((uint64_t)cfg_.f_mark_hz)  << 32) / cfg_.fs_hz);
  inc_space_ = (uint32_t)((((uint64_t)cfg_.f_space_hz) << 32) / cfg_.fs_hz);
  ramp_len_  = cfg_.ramp ? (cfg_.fs_hz / cfg_.baud) : 0;      // 1 bit
  ramp_step_ = ramp_len_ ? (65536u / ramp_len_) : 0;
}

uint32_t FskTx::samples_for(size_t n_bytes) const {
  uint64_t bits = (uint64_t)cfg_.lead_bits + 11ull * n_bytes + cfg_.tail_bits;
  return (uint32_t)((bits * cfg_.fs_hz + cfg_.baud - 1) / cfg_.baud);
}

bool FskTx::start(const uint8_t* bytes, size_t n) {
  if (state_ != IDLE || bytes == nullptr || n == 0) return false;
  buf_ = bytes; n_ = n; pos_ = 0;
  bits_left_ = 0; shreg_ = 0;
  lead_left_ = cfg_.lead_bits; tail_left_ = cfg_.tail_bits;
  phase_ = 0;                 // arranca en cruce por cero (sin escalón)
  bit_acc_ = 0; idx_ = 0;
  total_ = samples_for(n);
  load_next_bit_();
  state_ = RUN;
  return true;
}

void FskTx::abort() { state_ = IDLE; }

// Carga cur_bit_ con el siguiente bit a transmitir. false = ya no hay bits.
HART_IRAM bool FskTx::load_next_bit_() {
  if (lead_left_) { lead_left_--; cur_bit_ = 1; return true; }
  if (bits_left_ == 0 && pos_ < n_) {
    uint8_t b = buf_[pos_++];
    // start(0) | 8 datos LSB primero | paridad impar | stop(1)
    shreg_ = (uint16_t)((uint16_t)b << 1) | ((uint16_t)odd_parity_bit(b) << 9) | (1u << 10);
    bits_left_ = 11;
  }
  if (bits_left_) { cur_bit_ = shreg_ & 1; shreg_ >>= 1; bits_left_--; return true; }
  if (tail_left_) { tail_left_--; cur_bit_ = 1; return true; }
  return false;
}

HART_IRAM uint8_t FskTx::next() {
  if (state_ == IDLE) return cfg_.center;
  if (idx_ >= total_) { state_ = IDLE; return cfg_.center; }

  phase_ += cur_bit_ ? inc_mark_ : inc_space_;
  int32_t s = kSine[phase_ >> 24];

  // Envolvente (Q16): rampa de subida y de bajada de 1 bit
  uint32_t env = 65536;
  if (ramp_len_) {
    uint32_t left = total_ - idx_;
    if (idx_ < ramp_len_)  env = idx_ * ramp_step_;
    if (left < ramp_len_) { uint32_t e2 = left * ramp_step_; if (e2 < env) env = e2; }
    if (env > 65536) env = 65536;
  }
  int32_t v = (s * (int32_t)cfg_.amplitude * (int32_t)env) >> 23;   // s*amp/128
  int32_t out = (int32_t)cfg_.center + v;
  if (out < 0) out = 0; else if (out > 255) out = 255;

  // Reloj de bit (fs no tiene que ser múltiplo exacto de 1200)
  idx_++;
  bit_acc_ += cfg_.baud;
  if (bit_acc_ >= cfg_.fs_hz) {
    bit_acc_ -= cfg_.fs_hz;
    if (!load_next_bit_()) cur_bit_ = 1;   // si sobran muestras, marca
  }
  return (uint8_t)out;
}

}  // namespace hart

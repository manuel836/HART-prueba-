// hart_fsk_tx.h — Modulador FSK Bell 202 (HART) de fase continua.
//
// 100 % aritmética entera: next() se puede llamar desde una ISR del ESP32
// (en Xtensa NO se permite usar float dentro de ISR).
//
// Uso típico (ESP32):
//   FskTx tx; tx.configure(cfg);
//   tx.start(trama, n);            // desde una tarea
//   ISR del timer a cfg.fs_hz:     dac_write(tx.next()); if(!tx.busy()) detener_timer();
#pragma once
#include "hart_port.h"

namespace hart {

class FskTx {
public:
  struct Config {
    uint32_t fs_hz      = 38400;  // tasa de actualización del DAC (Hz)
    uint8_t  center     = 102;    // código DAC de reposo (≈ VREF = 1.32 V con 3.3 V)
    uint8_t  amplitude  = 46;     // amplitud pico en cuentas DAC (46 ≈ 450 mVpp en 250 Ω)
    uint8_t  lead_bits  = 2;      // bits de marca antes del primer start
    uint8_t  tail_bits  = 1;      // bits de marca después del último stop
    bool     ramp       = true;   // rampa de amplitud (1 bit) al inicio y al final
    uint16_t f_mark_hz  = 1200;   // '1'
    uint16_t f_space_hz = 2200;   // '0'
    uint16_t baud       = 1200;
  };

  void configure(const Config& c);
  const Config& config() const { return cfg_; }

  // Inicia una transmisión. 'bytes' debe seguir válido hasta que busy()==false.
  // Devuelve false si ya hay una transmisión en curso o n==0.
  bool start(const uint8_t* bytes, size_t n);
  void abort();
  bool busy() const { return state_ != IDLE; }

  // Siguiente muestra para el DAC (8 bits). En reposo devuelve 'center'.
  HART_IRAM uint8_t next();

  // Número total de muestras que durará una transmisión de n bytes.
  uint32_t samples_for(size_t n_bytes) const;

private:
  enum State : uint8_t { IDLE = 0, RUN = 1 };
  HART_IRAM bool load_next_bit_();

  Config   cfg_;
  uint32_t inc_mark_ = 0, inc_space_ = 0;   // incrementos de fase (Q32)
  uint32_t phase_ = 0;
  uint32_t bit_acc_ = 0;                    // reloj de bit fraccional (Bresenham)
  const uint8_t* buf_ = nullptr;
  size_t   n_ = 0, pos_ = 0;
  uint16_t shreg_ = 0;                      // bits pendientes del carácter actual
  uint8_t  bits_left_ = 0;
  uint8_t  lead_left_ = 0, tail_left_ = 0;
  uint8_t  cur_bit_ = 1;
  uint32_t total_ = 0, idx_ = 0;            // muestras totales / emitidas
  uint32_t ramp_len_ = 0, ramp_step_ = 0;   // rampa en Q16
  volatile State state_ = IDLE;
};

// Paridad impar HART: devuelve el bit de paridad para 'b'.
HART_FORCE_INLINE uint8_t odd_parity_bit(uint8_t b) {
  b ^= b >> 4; b ^= b >> 2; b ^= b >> 1;
  return (b & 1) ? 0 : 1;   // si ya hay # impar de unos, paridad = 0
}

}  // namespace hart

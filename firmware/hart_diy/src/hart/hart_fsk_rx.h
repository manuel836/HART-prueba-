// hart_fsk_rx.h — Demodulador FSK Bell 202 (HART) por software.
//
// Algoritmo (igual al de tools/hart_dsp.py, verificado en simulación):
//   1) Decimación por promedio (38.4 kHz -> 9.6 kHz, 8 muestras por bit).
//   2) Pasa-altas Butterworth de 2º orden (quita DC y 50/60 Hz).
//   3) Correladores en cuadratura a 1200 y 2200 Hz con ventana de 1 bit.
//      métrica m = (E1200 - E2200) / (E1200 + E2200)   (+ = marca '1').
//   4) Detección de portadora por amplitud con histéresis (norma: detectar
//      >=120 mVpp y no detectar <=80 mVpp).
//   5) UART por software: se sincroniza en cada flanco de start, muestrea
//      cada bit al final de su ventana, revisa paridad impar y stop.
//
// Corre en una TAREA (usa float). No llamar desde ISR.
#pragma once
#include "hart_port.h"

namespace hart {

enum : uint8_t {
  RX_PARITY_ERR  = 0x01,
  RX_FRAMING_ERR = 0x02,
  RX_ABORTED     = 0x04,   // se perdió la portadora a mitad de un carácter
};

class FskRx {
public:
  struct Config {
    float   fs_in_hz  = 38400.0f; // tasa REAL del ADC (mídela en el ESP32 y ajústala)
    uint8_t decim     = 4;        // 38400/4 = 9600 Hz internos
    float   cd_on     = 165.0f;   // umbral ON  (amplitud pico, cuentas ADC) ≈ 100 mVpp en el lazo
    float   cd_off    = 140.0f;   // umbral OFF (amplitud pico, cuentas ADC) ≈ 85 mVpp en el lazo
    float   hp_fc_hz  = 400.0f;   // corte del pasa-altas digital
    float   f_mark_hz = 1200.0f;
    float   f_space_hz= 2200.0f;
    float   baud      = 1200.0f;
  };

  typedef void (*ByteFn)(void* ctx, uint8_t value, uint8_t flags);
  typedef void (*CarrierFn)(void* ctx, bool on);

  bool configure(const Config& c);         // false si la configuración no es válida
  const Config& config() const { return cfg_; }
  void set_callbacks(ByteFn on_byte, CarrierFn on_carrier, void* ctx);
  void reset();

  // Alimenta muestras crudas del ADC (cuentas, sin restar offset).
  void push(const uint16_t* x, size_t n);
  void push(float x);

  bool  carrier()   const { return cd_; }
  float amplitude() const { return amp_s_; }   // amplitud pico suavizada (cuentas)
  float metric()    const { return m_prev_; }  // última métrica [-1, +1]

  // Estadísticas
  uint32_t bytes_ok = 0, bytes_bad = 0, bytes_aborted = 0, carrier_on_count = 0;

  static const int MAX_N = 16;  // máx. muestras por bit tras decimar

private:
  void process_(float y);
  float hpf_(float x);

  Config cfg_;
  ByteFn on_byte_ = nullptr; CarrierFn on_carrier_ = nullptr; void* ctx_ = nullptr;
  int   N_ = 8;         // largo del correlador (muestras)
  float nb_ = 8.0f;     // muestras por bit (float)
  float c1_[MAX_N], s1_[MAX_N], c2_[MAX_N], s2_[MAX_N];  // taps (viejo->nuevo)
  float buf_[2 * MAX_N]; int bi_ = 0;
  float b0_, b1_, b2_, a1_, a2_, x1_, x2_, y1_, y2_; bool hp_init_ = false;
  float acc_ = 0; uint8_t acc_n_ = 0;
  float m_prev_ = 0, amp_s_ = 0;
  bool  cd_ = false; int cd_cnt_ = 0;
  enum { HUNT, RECV } st_ = HUNT;
  bool  armed_ = false;
  float until_ = 0;   // muestras hasta el siguiente punto de muestreo
  int   bitk_ = 0;
  uint16_t bits_ = 0;
};

}  // namespace hart

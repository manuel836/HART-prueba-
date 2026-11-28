// adc_type1.h — Lo portable del ADC continuo del ESP32 (S6): leer los bloques del DMA en
// formato TYPE1 y medir la tasa REAL de muestreo. Sin nada del ESP32: se prueba en la PC.
//
// TYPE1 (ESP32 clásico, ADC1 por el I2S0): cada muestra es una palabra de 16 bits en
// little-endian; bits 15..12 = canal, bits 11..0 = dato de 12 bits.
//
// Orden: en el ESP32 clásico el I2S puede entregar las muestras intercambiadas de dos en
// dos (1, 0, 3, 2, ...). El demodulador no lo nota (se probó: las mismas tramas con y sin
// intercambio), pero 'cap' debe salir en orden: swap_pairs lo corrige (HART_ADC_SWAP_PAIRS,
// a verificar en H1 con 'tone' + 'cap' + tools/analyze_capture.py).
#pragma once
#include "hart_port.h"

namespace hart {

struct Type1Stats {
  uint32_t samples = 0;         // muestras del canal pedido
  uint32_t other_channel = 0;   // palabras de otro canal (no debería haber: un solo canal)
  uint32_t odd_bytes = 0;       // bytes sueltos al final de un bloque (no debería haber)
};

// Saca las muestras del canal 'channel' de un bloque del DMA. swap_pairs: intercambia cada
// par de muestras consecutivas del bloque (los bloques siempre traen un número par).
// Devuelve cuántas escribió en out (hasta max).
size_t adc_type1_extract(const uint8_t* buf, size_t len, uint8_t channel, bool swap_pairs, uint16_t* out,
                         size_t max, Type1Stats* stats = nullptr);

// Tasa real del ADC: cuenta muestras contra el reloj en microsegundos, en ventanas de
// window_us. hz() es la de la última ventana completa (0 hasta que haya una).
class AdcRateMeter {
public:
  explicit AdcRateMeter(uint32_t window_us = 1000000) : window_us_(window_us) {}
  void reset(uint64_t now_us);
  void add(uint32_t n_samples, uint64_t now_us);
  bool ready() const { return windows_ > 0; }
  float hz() const { return hz_; }
  uint32_t windows() const { return windows_; }

private:
  uint32_t window_us_;
  uint64_t t0_ = 0;
  uint64_t count_ = 0;
  bool started_ = false;
  uint32_t windows_ = 0;
  float hz_ = 0;
};

// ¿La tasa medida sirve? FskRx funciona con la tasa real si se la dan (Config::fs_in_hz);
// más de ±10 % del nominal indica un ADC mal configurado o un reloj medido mal.
bool adc_rate_plausible(float measured_hz, float nominal_hz, float tolerance = 0.10f);

}  // namespace hart

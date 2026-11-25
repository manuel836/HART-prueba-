// hart_phy.h — Capa física HART (módem FSK Bell 202).
//   ESP32: ADC continuo en GPIO34 -> FskRx (core 1); GPTimer + ISR en IRAM -> FskTx -> DAC1;
//          TX_EN (GPIO33) solo en alto mientras se transmite (CLAUDE.md §6.4).
//   Placa virtual: canal simulado en modo bytes o analógico (docs/simulacion.md §3.2).
//
// Se declara en S1 junto con las demás interfaces; se implementa y se afina en S2
// (HartMaster y canal virtual).
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace hal {

struct HartPhy {
  virtual ~HartPhy() {}
  // Transmite una trama completa (preámbulos incluidos). No bloquea: false si ya está
  // transmitiendo. Escuchar antes de hablar es responsabilidad de quien llama.
  virtual bool send(const uint8_t* frame, size_t n) = 0;
  virtual bool tx_busy() = 0;
  virtual void abort_tx() = 0;   // corta la transmisión y deja TX_EN en bajo de inmediato
  // Bytes recibidos (incluido el eco propio) con banderas hart::RX_*; false si no hay.
  virtual bool read_byte(uint8_t& value, uint8_t& flags) = 0;
  virtual bool carrier() = 0;
  virtual float carrier_amplitude() = 0;   // amplitud pico suavizada (cuentas del ADC)
  virtual float adc_rate_hz() = 0;         // tasa REAL medida del ADC
  // Captura de muestras crudas del ADC (comando cap): pide n muestras y luego se leen.
  virtual bool start_capture(size_t n) = 0;
  virtual size_t read_capture(uint16_t* dst, size_t max) = 0;
};

}  // namespace hal

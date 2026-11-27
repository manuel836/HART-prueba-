// hart_phy.h — Capa física HART (módem FSK Bell 202).
//   ESP32: ADC continuo en GPIO34 -> FskRx (core 1); GPTimer + ISR en IRAM -> FskTx -> DAC1;
//          TX_EN (GPIO33) solo en alto mientras se transmite (CLAUDE.md §6.4).
//   Placa virtual: canal simulado en modo bytes o analógico (docs/simulacion.md §3.2).
//
// S1 la declaró; S2 la implementa en la placa virtual (modo bytes y modo analógico) y S6
// en el ESP32.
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
  // Captura de muestras crudas del ADC (comando cap): pide n muestras; se van leyendo
  // conforme llegan. false si esta PHY no entrega muestras (p. ej. el modo bytes).
  virtual bool start_capture(size_t n) = 0;
  virtual size_t read_capture(uint16_t* dst, size_t max) = 0;   // saca las ya capturadas
  virtual bool capturing() = 0;                                   // faltan muestras por capturar
  // Tono de prueba continuo (1200 o 2200 Hz) por ms milisegundos, con TX_EN en alto solo
  // mientras dura. false si esta PHY no lo soporta o ya está transmitiendo.
  virtual bool start_tone(uint16_t hz, uint32_t ms) = 0;
  // Ajustes del módem (S4): código de reposo y amplitud del DAC (TX) y umbrales de
  // portadora en cuentas del ADC (RX). Se aplican en cuanto la PHY no está transmitiendo.
  // false si esta PHY no los usa (la placa virtual en modo bytes).
  virtual bool set_modem(uint8_t dac_center, uint8_t dac_amplitude, uint16_t cd_on, uint16_t cd_off) {
    (void)dac_center; (void)dac_amplitude; (void)cd_on; (void)cd_off;
    return false;
  }
};

}  // namespace hal

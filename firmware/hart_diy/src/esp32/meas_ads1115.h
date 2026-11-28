// meas_ads1115.h — hal::MeasIO con el ADS1115 por Wire (S6, CLAUDE.md §6.5): I2C a 100 kHz
// en GPIO21/22 desde el core 0, single-shot a 128 SPS alternando AIN0-1 (shunt, ±0.256 V)
// y AIN2-3 (bornes, ±2.048 V). Los registros los arma src/hart/ads1115 (probado en PC).
//
// No bloquea más que una transacción I2C: fetch() no pregunta al ADS1115 hasta que pasó el
// tiempo de una conversión (1/128 s + 10 %). Si el ADS1115 no contesta, start()/fetch()
// fallan y app::Meas deja la medición inválida: hart::LoopPower abre K1 (CLAUDE.md §2.4).
#pragma once
#if defined(ARDUINO_ARCH_ESP32)
#include <Arduino.h>
#include "../hal/meas_io.h"

namespace esp32hw {

class MeasAds1115 : public hal::MeasIO {
public:
  bool begin();                       // Wire + ¿contesta el ADS1115 en 0x48?
  bool start(hal::MeasChannel ch) override;
  hal::MeasStatus fetch(int16_t& counts) override;
  bool present() const { return present_; }
  uint32_t errors() const { return errors_; }

private:
  bool write_reg_(uint8_t reg, uint16_t v);
  bool read_reg_(uint8_t reg, uint16_t& v);

  uint16_t cfg_shunt_ = 0, cfg_term_ = 0;
  uint32_t wait_us_ = 0, t_start_us_ = 0;
  bool started_ = false, present_ = false;
  uint32_t errors_ = 0;
};

}  // namespace esp32hw
#endif

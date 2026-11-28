// meas_ads1115.cpp — ver meas_ads1115.h
#if defined(ARDUINO_ARCH_ESP32)
#include "meas_ads1115.h"
#include <Wire.h>
#include "../../config.h"
#include "../hart/ads1115.h"

namespace esp32hw {

static const uint16_t SPS = 128;

bool MeasAds1115::begin() {
  using namespace hart::ads1115;
  uint8_t pga_ma = 0, pga_v = 0, dr = 0;
  pga_code(MEAS_FSR_MA_V, pga_ma);
  pga_code(MEAS_FSR_V_V, pga_v);
  dr_code(SPS, dr);
  cfg_shunt_ = config_single_shot(MUX_AIN0_AIN1, pga_ma, dr);
  cfg_term_ = config_single_shot(MUX_AIN2_AIN3, pga_v, dr);
  wait_us_ = conversion_us(SPS);
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, 100000);
  Wire.setTimeOut(20);
  Wire.beginTransmission(ADS1115_ADDR);
  present_ = Wire.endTransmission() == 0;
  return present_;
}

bool MeasAds1115::write_reg_(uint8_t reg, uint16_t v) {
  Wire.beginTransmission(ADS1115_ADDR);
  Wire.write(reg);
  Wire.write((uint8_t)(v >> 8));
  Wire.write((uint8_t)(v & 0xFF));
  return Wire.endTransmission() == 0;
}

bool MeasAds1115::read_reg_(uint8_t reg, uint16_t& v) {
  Wire.beginTransmission(ADS1115_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;   // repeated start
  if (Wire.requestFrom((uint8_t)ADS1115_ADDR, (uint8_t)2) != 2) return false;
  uint8_t hi = (uint8_t)Wire.read();
  uint8_t lo = (uint8_t)Wire.read();
  v = (uint16_t)((hi << 8) | lo);
  return true;
}

bool MeasAds1115::start(hal::MeasChannel ch) {
  started_ = false;
  if (!write_reg_(hart::ads1115::REG_CONFIG, ch == hal::MeasChannel::SHUNT ? cfg_shunt_ : cfg_term_)) {
    errors_++;
    return false;
  }
  t_start_us_ = micros();
  started_ = true;
  return true;
}

hal::MeasStatus MeasAds1115::fetch(int16_t& counts) {
  if (!started_) return hal::MeasStatus::FAILED;
  uint32_t dt = micros() - t_start_us_;
  if (dt < wait_us_) return hal::MeasStatus::BUSY;          // sin tráfico I2C mientras convierte
  uint16_t cfg = 0, conv = 0;
  if (!read_reg_(hart::ads1115::REG_CONFIG, cfg)) { errors_++; started_ = false; return hal::MeasStatus::FAILED; }
  if (!hart::ads1115::conversion_done(cfg)) {
    if (dt > 4u * wait_us_) { errors_++; started_ = false; return hal::MeasStatus::FAILED; }   // no termina nunca
    return hal::MeasStatus::BUSY;
  }
  if (!read_reg_(hart::ads1115::REG_CONVERSION, conv)) { errors_++; started_ = false; return hal::MeasStatus::FAILED; }
  started_ = false;
  counts = (int16_t)conv;
  return hal::MeasStatus::READY;
}

}  // namespace esp32hw
#endif

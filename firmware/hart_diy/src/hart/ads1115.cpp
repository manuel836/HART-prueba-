// ads1115.cpp — ver ads1115.h
#include "ads1115.h"

namespace hart {
namespace ads1115 {

bool pga_code(float fsr, uint8_t& code) {
  static const float FSR[6] = {6.144f, 4.096f, 2.048f, 1.024f, 0.512f, 0.256f};
  for (uint8_t i = 0; i < 6; i++) {
    float d = fsr - FSR[i];
    if (d < 0.0005f && d > -0.0005f) { code = i; return true; }
  }
  return false;
}

bool dr_code(uint16_t sps, uint8_t& code) {
  static const uint16_t SPS[8] = {8, 16, 32, 64, 128, 250, 475, 860};
  for (uint8_t i = 0; i < 8; i++)
    if (SPS[i] == sps) { code = i; return true; }
  return false;
}

uint16_t config_single_shot(uint8_t mux, uint8_t pga, uint8_t dr) {
  return (uint16_t)(0x8000u |                         // OS: empezar
                    ((uint16_t)(mux & 7u) << 12) |
                    ((uint16_t)(pga & 7u) << 9) |
                    0x0100u |                         // MODE: single-shot
                    ((uint16_t)(dr & 7u) << 5) |
                    0x0003u);                         // COMP_QUE = 11: comparador apagado
}

uint32_t conversion_us(uint16_t sps) {
  if (!sps) return 0;
  return (uint32_t)(1000000u / sps) * 11u / 10u + 100u;   // +10 % del oscilador y 0.1 ms
}

}  // namespace ads1115
}  // namespace hart

// ads1115.h — Registros del ADS1115 (S6), sin I2C: el driver del ESP32 (src/esp32/
// meas_ads1115.*) solo mueve estos bytes por Wire. Se prueba en la PC con los valores del
// datasheet (TI SBAS444): el registro de configuración por defecto es 0x8583.
//
// Config (16 bits, MSB primero en el bus):
//   15     OS        1 = empieza una conversión (escritura) / 1 = no está convirtiendo (lectura)
//   14..12 MUX       000 = AIN0−AIN1, 011 = AIN2−AIN3, 100..111 = AINx contra GND
//   11..9  PGA       000 ±6.144 V, 001 ±4.096, 010 ±2.048, 011 ±1.024, 100 ±0.512, 101 ±0.256
//   8      MODE      1 = single-shot
//   7..5   DR        000 8 SPS ... 100 128 SPS ... 111 860 SPS
//   4..0   COMP_*    00011 = comparador apagado (ALERT en alta impedancia)
#pragma once
#include "hart_port.h"

namespace hart {
namespace ads1115 {

enum Reg : uint8_t { REG_CONVERSION = 0x00, REG_CONFIG = 0x01 };

enum Mux : uint8_t { MUX_AIN0_AIN1 = 0, MUX_AIN0_AIN3 = 1, MUX_AIN1_AIN3 = 2, MUX_AIN2_AIN3 = 3,
                     MUX_AIN0_GND = 4, MUX_AIN1_GND = 5, MUX_AIN2_GND = 6, MUX_AIN3_GND = 7 };

// Código PGA para el fondo de escala en voltios (6.144, 4.096, 2.048, 1.024, 0.512, 0.256).
// false si no es uno de esos.
bool pga_code(float fsr_v, uint8_t& code);
// Código DR para las muestras por segundo (8, 16, 32, 64, 128, 250, 475, 860). false si no existe.
bool dr_code(uint16_t sps, uint8_t& code);

// Palabra de configuración para UNA conversión single-shot (OS = 1), comparador apagado.
uint16_t config_single_shot(uint8_t mux, uint8_t pga, uint8_t dr);
// Leído el registro de configuración: true si ya terminó la conversión (OS = 1)
inline bool conversion_done(uint16_t config_read) { return (config_read & 0x8000u) != 0; }
// Dos bytes del registro de conversión (MSB primero) -> cuentas con signo
inline int16_t counts(uint8_t msb, uint8_t lsb) { return (int16_t)(uint16_t)((msb << 8) | lsb); }
// Tiempo de una conversión en microsegundos (1/SPS) con el margen del oscilador interno (±10 %)
uint32_t conversion_us(uint16_t sps);

}  // namespace ads1115
}  // namespace hart

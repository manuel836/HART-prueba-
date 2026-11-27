// settings.h — Ajustes guardados en hal::KvStore (NVS en el ESP32, archivo JSON en la PC).
//
// S1: la calibración de 2 puntos de mA y V (load_meas_cal / save_meas_cal).
// S4: los ajustes del módem y del maestro, y el WiFi de la placa:
//
//   clave        rango                     qué es
//   tx_amp       30..70 cuentas del DAC    amplitud de TX (46 ≈ 0.43 Vpp sobre 250 Ω)
//   dac_centro   80..124                   código de reposo del DAC (≈ VREF = 1.32 V)
//   cd_on        100..330 cuentas del ADC  umbral de portadora ON  (165 ≈ 100 mVpp en el lazo)
//   cd_off       60..cd_on-10              umbral de portadora OFF (140 ≈ 85 mVpp)
//   cd           "<on> <off>"              los dos umbrales juntos (solo la CLI)
//   maestro      secundario | primario     bit 7 de la dirección y RT1 (CLAUDE.md §2.6)
//   wifi_ssid    1..32 caracteres ASCII    nombre del WiFi de la placa (se aplica al reiniciar)
//   wifi_clave   8..63 caracteres ASCII    clave WPA2 (nunca se muestra; se aplica al reiniciar)
//
// Un valor fuera de rango se rechaza con un mensaje que dice el rango. Al cargar, lo que
// esté guardado fuera de rango (NVS dañada, otra versión) queda en el valor de fábrica.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "../../config.h"
#include "../hal/kv_store.h"
#include "../hart/loop_power.h"

namespace app {

// Claves (≤ 15 caracteres por el límite de NVS)
#define APP_KEY_CAL_MA_GAIN   "cal_ma_g"
#define APP_KEY_CAL_MA_OFFSET "cal_ma_o"
#define APP_KEY_CAL_V_GAIN    "cal_v_g"
#define APP_KEY_CAL_V_OFFSET  "cal_v_o"
#define APP_KEY_TX_AMP        "tx_amp"
#define APP_KEY_DAC_CENTER    "dac_ctr"
#define APP_KEY_CD_ON         "cd_on"
#define APP_KEY_CD_OFF        "cd_off"
#define APP_KEY_PRIMARY       "primario"
#define APP_KEY_WIFI_SSID     "wifi_ssid"
#define APP_KEY_WIFI_PASS     "wifi_pass"

// Carga la calibración guardada sobre c (conserva shunt_ohm y divider). Devuelve true si
// había una calibración válida; si no (o si está fuera de rango), deja la de fábrica.
bool load_meas_cal(hal::KvStore& kv, hart::MeasCal& c);
bool save_meas_cal(hal::KvStore& kv, const hart::MeasCal& c);

// Rangos (también los muestra la web)
const int SET_TX_AMP_MIN = 30, SET_TX_AMP_MAX = 70;
const int SET_DAC_CENTER_MIN = 80, SET_DAC_CENTER_MAX = 124;
const int SET_CD_ON_MIN = 100, SET_CD_ON_MAX = 330;
const int SET_CD_OFF_MIN = 60, SET_CD_GAP = 10;          // cd_off <= cd_on - SET_CD_GAP
const int SET_SSID_MAX = 32, SET_PASS_MIN = 8, SET_PASS_MAX = 63;
// mVpp por cuenta de amplitud del DAC sobre 250 Ω solos (S2b: 46 cuentas -> 425 mVpp)
const float SET_TX_MVPP_PER_COUNT = 425.0f / 46.0f;

struct Settings {
  uint8_t  tx_amp = HART_DAC_AMPLITUDE;
  uint8_t  dac_center = HART_DAC_CENTER;
  uint16_t cd_on = HART_CD_ON_COUNTS;
  uint16_t cd_off = HART_CD_OFF_COUNTS;
  bool     primary = HART_PRIMARY_MASTER != 0;
  char     wifi_ssid[SET_SSID_MAX + 1];
  char     wifi_pass[SET_PASS_MAX + 1];
  Settings();
  bool same_modem(const Settings& o) const {
    return tx_amp == o.tx_amp && dac_center == o.dac_center && cd_on == o.cd_on && cd_off == o.cd_off;
  }
  bool default_pass() const;          // la clave de fábrica (hay que cambiarla)
};

// Cambia UNA clave de s a partir de texto ("46", "primario", "HART-DIY"...). No guarda.
// false (y why con el porqué, incluido el rango) si la clave no existe o el valor no vale.
bool settings_set(Settings& s, const char* key, const char* value, char* why, size_t n);
// Reglas entre campos (cd_off < cd_on). false + why si no se cumplen.
bool settings_check(const Settings& s, char* why, size_t n);
// Carga lo guardado sobre los valores de fábrica; cada campo inválido queda de fábrica.
// Devuelve cuántos campos se cargaron.
int  settings_load(hal::KvStore& kv, Settings& s);
bool settings_save(hal::KvStore& kv, const Settings& s);
bool settings_erase(hal::KvStore& kv);   // borra los ajustes (no la calibración)

// Nombres de las claves en el orden de la tabla de arriba (para la CLI y la web)
extern const char* const SETTING_KEYS[];
extern const int N_SETTING_KEYS;

}  // namespace app

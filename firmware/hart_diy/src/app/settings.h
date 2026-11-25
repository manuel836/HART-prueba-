// settings.h — Ajustes guardados en hal::KvStore (NVS en el ESP32, archivo en la PC).
//
// S1: solo la calibración de 2 puntos de mA y V. En S4 se agregan amplitud de TX,
// centro del DAC, umbrales de portadora, maestro primario/secundario y WiFi.
#pragma once
#include "../hal/kv_store.h"
#include "../hart/loop_power.h"

namespace app {

// Claves (≤ 15 caracteres por el límite de NVS)
#define APP_KEY_CAL_MA_GAIN   "cal_ma_g"
#define APP_KEY_CAL_MA_OFFSET "cal_ma_o"
#define APP_KEY_CAL_V_GAIN    "cal_v_g"
#define APP_KEY_CAL_V_OFFSET  "cal_v_o"

// Carga la calibración guardada sobre c (conserva shunt_ohm y divider). Devuelve true si
// había una calibración válida; si no (o si está fuera de rango), deja la de fábrica.
bool load_meas_cal(hal::KvStore& kv, hart::MeasCal& c);
bool save_meas_cal(hal::KvStore& kv, const hart::MeasCal& c);

}  // namespace app

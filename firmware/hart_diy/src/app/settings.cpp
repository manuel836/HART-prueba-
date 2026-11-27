// settings.cpp — ver settings.h
#include "settings.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace app {

static bool sane_gain(float g) { return g > 0.5f && g < 1.5f; }   // mismo criterio que two_point_cal

bool load_meas_cal(hal::KvStore& kv, hart::MeasCal& c) {
  float mg = 1.0f, mo = 0.0f, vg = 1.0f, vo = 0.0f;
  bool have = kv.get_float(APP_KEY_CAL_MA_GAIN, mg) && kv.get_float(APP_KEY_CAL_MA_OFFSET, mo) &&
              kv.get_float(APP_KEY_CAL_V_GAIN, vg) && kv.get_float(APP_KEY_CAL_V_OFFSET, vo);
  if (!have || !sane_gain(mg) || !sane_gain(vg) || !isfinite(mo) || !isfinite(vo) ||
      fabsf(mo) > 5.0f || fabsf(vo) > 10.0f) {
    c.ma_gain = 1.0f; c.ma_offset = 0.0f; c.v_gain = 1.0f; c.v_offset = 0.0f;
    return false;
  }
  c.ma_gain = mg; c.ma_offset = mo; c.v_gain = vg; c.v_offset = vo;
  return true;
}

bool save_meas_cal(hal::KvStore& kv, const hart::MeasCal& c) {
  bool ok = kv.set_float(APP_KEY_CAL_MA_GAIN, c.ma_gain) && kv.set_float(APP_KEY_CAL_MA_OFFSET, c.ma_offset) &&
            kv.set_float(APP_KEY_CAL_V_GAIN, c.v_gain) && kv.set_float(APP_KEY_CAL_V_OFFSET, c.v_offset);
  return kv.commit() && ok;
}

// ------------------------------------------------------------------ ajustes S4
const char* const SETTING_KEYS[] = {"tx_amp", "dac_centro", "cd_on", "cd_off", "maestro", "wifi_ssid", "wifi_clave"};
const int N_SETTING_KEYS = (int)(sizeof SETTING_KEYS / sizeof SETTING_KEYS[0]);

static void copy_str(char* dst, size_t n, const char* src) {
  strncpy(dst, src, n - 1);
  dst[n - 1] = '\0';
}

Settings::Settings() {
  copy_str(wifi_ssid, sizeof wifi_ssid, WIFI_AP_SSID);
  copy_str(wifi_pass, sizeof wifi_pass, WIFI_AP_PASS);
}

bool Settings::default_pass() const { return strcmp(wifi_pass, WIFI_AP_PASS) == 0; }

static bool parse_int(const char* s, long& out) {
  if (!s || !*s) return false;
  char* end = nullptr;
  long v = strtol(s, &end, 10);
  if (*end != '\0') return false;
  out = v;
  return true;
}

static bool printable_ascii(const char* s) {
  for (const unsigned char* p = (const unsigned char*)s; *p; p++)
    if (*p < 0x20 || *p > 0x7E) return false;
  return true;
}

static bool eq(const char* a, const char* b) {
  for (; *a && *b; a++, b++) {
    char x = *a >= 'A' && *a <= 'Z' ? (char)(*a + 32) : *a;
    char y = *b >= 'A' && *b <= 'Z' ? (char)(*b + 32) : *b;
    if (x != y) return false;
  }
  return *a == *b;
}

bool settings_set(Settings& s, const char* key, const char* value, char* why, size_t n) {
  long v = 0;
  if (!key || !value) { snprintf(why, n, "falta la clave o el valor"); return false; }
  if (eq(key, "tx_amp")) {
    if (!parse_int(value, v) || v < SET_TX_AMP_MIN || v > SET_TX_AMP_MAX) {
      snprintf(why, n, "tx_amp debe ser un entero de %d a %d cuentas del DAC (de fabrica %d)", SET_TX_AMP_MIN,
               SET_TX_AMP_MAX, HART_DAC_AMPLITUDE);
      return false;
    }
    s.tx_amp = (uint8_t)v;
  } else if (eq(key, "dac_centro")) {
    if (!parse_int(value, v) || v < SET_DAC_CENTER_MIN || v > SET_DAC_CENTER_MAX) {
      snprintf(why, n, "dac_centro debe ser un entero de %d a %d (de fabrica %d)", SET_DAC_CENTER_MIN,
               SET_DAC_CENTER_MAX, HART_DAC_CENTER);
      return false;
    }
    s.dac_center = (uint8_t)v;
  } else if (eq(key, "cd_on")) {
    if (!parse_int(value, v) || v < SET_CD_ON_MIN || v > SET_CD_ON_MAX) {
      snprintf(why, n, "cd_on debe ser un entero de %d a %d cuentas (de fabrica %d, ~100 mVpp en el lazo)",
               SET_CD_ON_MIN, SET_CD_ON_MAX, HART_CD_ON_COUNTS);
      return false;
    }
    s.cd_on = (uint16_t)v;
  } else if (eq(key, "cd_off")) {
    if (!parse_int(value, v) || v < SET_CD_OFF_MIN || v > SET_CD_ON_MAX - SET_CD_GAP) {
      snprintf(why, n, "cd_off debe ser un entero de %d a %d cuentas y al menos %d menos que cd_on (de fabrica %d)",
               SET_CD_OFF_MIN, SET_CD_ON_MAX - SET_CD_GAP, SET_CD_GAP, HART_CD_OFF_COUNTS);
      return false;
    }
    s.cd_off = (uint16_t)v;
  } else if (eq(key, "cd")) {             // los dos umbrales juntos: "cd 165 140"
    char a[16] = "", b[16] = "";
    const char* sp = strchr(value, ' ');
    if (!sp || (size_t)(sp - value) >= sizeof a) { snprintf(why, n, "uso: cd <on> <off>   (p. ej. cd 165 140)"); return false; }
    memcpy(a, value, (size_t)(sp - value));
    while (*sp == ' ') sp++;
    strncpy(b, sp, sizeof b - 1);
    Settings t = s;
    if (!settings_set(t, "cd_on", a, why, n) || !settings_set(t, "cd_off", b, why, n)) return false;
    s = t;
  } else if (eq(key, "maestro")) {
    if (eq(value, "primario") || eq(value, "1")) s.primary = true;
    else if (eq(value, "secundario") || eq(value, "0")) s.primary = false;
    else { snprintf(why, n, "maestro debe ser 'secundario' (recomendado) o 'primario'"); return false; }
  } else if (eq(key, "wifi_ssid")) {
    size_t l = strlen(value);
    if (l < 1 || l > (size_t)SET_SSID_MAX || !printable_ascii(value)) {
      snprintf(why, n, "wifi_ssid debe tener de 1 a %d caracteres ASCII (sin acentos ni enie)", SET_SSID_MAX);
      return false;
    }
    copy_str(s.wifi_ssid, sizeof s.wifi_ssid, value);
  } else if (eq(key, "wifi_clave")) {
    size_t l = strlen(value);
    if (l < (size_t)SET_PASS_MIN || l > (size_t)SET_PASS_MAX || !printable_ascii(value)) {
      snprintf(why, n, "wifi_clave debe tener de %d a %d caracteres ASCII (WPA2; sin acentos ni enie)", SET_PASS_MIN,
               SET_PASS_MAX);
      return false;
    }
    copy_str(s.wifi_pass, sizeof s.wifi_pass, value);
  } else {
    snprintf(why, n, "no existe el ajuste '%s' (tx_amp, dac_centro, cd_on, cd_off, maestro, wifi_ssid, wifi_clave)",
             key);
    return false;
  }
  return true;
}

bool settings_check(const Settings& s, char* why, size_t n) {
  if (s.cd_off + SET_CD_GAP > s.cd_on) {
    snprintf(why, n, "cd_off (%u) debe quedar al menos %d cuentas abajo de cd_on (%u): si no, la portadora "
             "parpadea con el ruido. Cambia los dos juntos: 'set cd <on> <off>'", s.cd_off, SET_CD_GAP, s.cd_on);
    return false;
  }
  if ((int)s.dac_center - (int)s.tx_amp < 0 || (int)s.dac_center + (int)s.tx_amp > 255) {
    snprintf(why, n, "dac_centro +- tx_amp se sale del DAC de 8 bits");
    return false;
  }
  return true;
}

int settings_load(hal::KvStore& kv, Settings& s) {
  Settings d;          // de fábrica
  s = d;
  int loaded = 0;
  int32_t v = 0;
  char t[SET_PASS_MAX + 2];
  char why[8];
  auto num = [&](const char* kvkey, const char* key) {
    if (!kv.get_int(kvkey, v)) return;
    char b[16];
    snprintf(b, sizeof b, "%ld", (long)v);
    Settings tmp = s;
    if (settings_set(tmp, key, b, why, sizeof why)) { s = tmp; loaded++; }
  };
  num(APP_KEY_TX_AMP, "tx_amp");
  num(APP_KEY_DAC_CENTER, "dac_centro");
  num(APP_KEY_CD_ON, "cd_on");
  num(APP_KEY_CD_OFF, "cd_off");
  num(APP_KEY_PRIMARY, "maestro");
  if (kv.get_str(APP_KEY_WIFI_SSID, t, sizeof t) && settings_set(s, "wifi_ssid", t, why, sizeof why)) loaded++;
  if (kv.get_str(APP_KEY_WIFI_PASS, t, sizeof t) && settings_set(s, "wifi_clave", t, why, sizeof why)) loaded++;
  if (!settings_check(s, why, sizeof why)) {      // combinación inválida: los umbrales de fábrica
    s.cd_on = d.cd_on;
    s.cd_off = d.cd_off;
  }
  return loaded;
}

bool settings_save(hal::KvStore& kv, const Settings& s) {
  bool ok = kv.set_int(APP_KEY_TX_AMP, s.tx_amp) && kv.set_int(APP_KEY_DAC_CENTER, s.dac_center) &&
            kv.set_int(APP_KEY_CD_ON, s.cd_on) && kv.set_int(APP_KEY_CD_OFF, s.cd_off) &&
            kv.set_int(APP_KEY_PRIMARY, s.primary ? 1 : 0) && kv.set_str(APP_KEY_WIFI_SSID, s.wifi_ssid) &&
            kv.set_str(APP_KEY_WIFI_PASS, s.wifi_pass);
  return kv.commit() && ok;
}

bool settings_erase(hal::KvStore& kv) {
  const char* keys[] = {APP_KEY_TX_AMP, APP_KEY_DAC_CENTER, APP_KEY_CD_ON, APP_KEY_CD_OFF,
                        APP_KEY_PRIMARY, APP_KEY_WIFI_SSID, APP_KEY_WIFI_PASS};
  bool ok = true;
  for (const char* k : keys) ok = kv.erase(k) && ok;
  return kv.commit() && ok;
}

}  // namespace app

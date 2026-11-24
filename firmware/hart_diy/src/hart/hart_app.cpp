// hart_app.cpp — ver hart_app.h
#include "hart_app.h"
#include <string.h>
#include <stdio.h>

namespace hart {

// --------------------------------------------------------------- utilidades
float be_float(const uint8_t* p) {
  uint32_t u = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
  float f; memcpy(&f, &u, 4); return f;
}
void put_be_float(uint8_t* p, float v) {
  uint32_t u; memcpy(&u, &v, 4);
  p[0] = (uint8_t)(u >> 24); p[1] = (uint8_t)(u >> 16); p[2] = (uint8_t)(u >> 8); p[3] = (uint8_t)u;
}
uint16_t be_u16(const uint8_t* p) { return (uint16_t)((p[0] << 8) | p[1]); }
uint32_t be_u24(const uint8_t* p) { return ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2]; }

void unpack_ascii(const uint8_t* in, size_t nbytes, char* out) {
  size_t o = 0;
  for (size_t i = 0; i + 2 < nbytes; i += 3) {
    uint32_t v = ((uint32_t)in[i] << 16) | ((uint32_t)in[i + 1] << 8) | in[i + 2];
    for (int sh = 18; sh >= 0; sh -= 6) {
      uint8_t c = (v >> sh) & 0x3F;
      if (c < 0x20) c |= 0x40;          // 0x00..0x1F -> '@'..'_' ; 0x20..0x3F -> ' '..'?'
      out[o++] = (char)c;
    }
  }
  out[o] = 0;
}

size_t pack_ascii(const char* s, uint8_t* out, size_t nbytes) {
  size_t nch = nbytes / 3 * 4, len = strlen(s);
  for (size_t i = 0; i < nbytes / 3; i++) {
    uint32_t v = 0;
    for (int k = 0; k < 4; k++) {
      size_t idx = i * 4 + k;
      char ch = idx < len ? s[idx] : ' ';
      if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
      v = (v << 6) | ((uint8_t)ch & 0x3F);
    }
    out[i * 3] = (uint8_t)(v >> 16); out[i * 3 + 1] = (uint8_t)(v >> 8); out[i * 3 + 2] = (uint8_t)v;
  }
  return nch;
}

void rtrim(char* s) {
  size_t n = strlen(s);
  while (n && (s[n - 1] == ' ' || s[n - 1] == 0)) s[--n] = 0;
}

// --------------------------------------------------------------- comandos
bool decode_cmd0(const uint8_t* p, uint8_t n, Cmd0& o) {
  if (n < 12) return false;
  o = Cmd0();
  o.expansion = p[0];
  o.byte1 = p[1]; o.byte2 = p[2];
  o.expanded_device_type = be_u16(p + 1);
  o.min_preambles_m2s = p[3];
  o.hart_revision = p[4];
  o.device_revision = p[5];
  o.software_revision = p[6];
  o.hardware_revision = (uint8_t)(p[7] >> 3);
  o.physical_signaling = (uint8_t)(p[7] & 0x07);
  o.flags = p[8];
  o.device_id = be_u24(p + 9);
  if (n >= 17) {
    o.has_h6 = true;
    o.min_preambles_s2m = p[12];
    o.max_device_vars = p[13];
    o.config_change_counter = be_u16(p + 14);
    o.ext_status = p[16];
  }
  if (n >= 22 && o.hart_revision >= 7) {
    o.has_h7 = true;
    o.manufacturer_id16 = be_u16(p + 17);
    o.private_label16 = be_u16(p + 19);
    o.device_profile = p[21];
  }
  return o.expansion == 254;
}

bool decode_cmd1(const uint8_t* p, uint8_t n, Cmd1& o) {
  if (n < 5) return false;
  o.units = p[0]; o.pv = be_float(p + 1); return true;
}

bool decode_cmd2(const uint8_t* p, uint8_t n, Cmd2& o) {
  if (n < 8) return false;
  o.current_ma = be_float(p); o.percent = be_float(p + 4); return true;
}

bool decode_cmd3(const uint8_t* p, uint8_t n, Cmd3& o) {
  if (n < 4) return false;
  o = Cmd3();
  o.current_ma = be_float(p);
  uint8_t k = 0;
  for (uint8_t off = 4; off + 5 <= n && k < 4; off += 5, k++) {
    o.units[k] = p[off]; o.value[k] = be_float(p + off + 1);
  }
  o.n_vars = k;
  return true;
}

bool decode_cmd12(const uint8_t* p, uint8_t n, Cmd12& o) {
  if (n < 24) return false;
  unpack_ascii(p, 24, o.message); rtrim(o.message); return true;
}

bool decode_cmd13(const uint8_t* p, uint8_t n, Cmd13& o) {
  if (n < 21) return false;
  unpack_ascii(p, 6, o.tag); rtrim(o.tag);
  unpack_ascii(p + 6, 12, o.descriptor); rtrim(o.descriptor);
  o.day = p[18]; o.month = p[19]; o.year = (uint16_t)(1900 + p[20]);
  return true;
}

bool decode_cmd14(const uint8_t* p, uint8_t n, Cmd14& o) {
  if (n < 16) return false;
  o.sensor_serial = be_u24(p); o.units = p[3];
  o.upper_limit = be_float(p + 4); o.lower_limit = be_float(p + 8); o.min_span = be_float(p + 12);
  return true;
}

bool decode_cmd15(const uint8_t* p, uint8_t n, Cmd15& o) {
  if (n < 17) return false;
  o = Cmd15();
  o.alarm_code = p[0]; o.transfer_fn = p[1]; o.range_units = p[2];
  o.urv = be_float(p + 3); o.lrv = be_float(p + 7); o.damping_s = be_float(p + 11);
  o.write_protect = p[15]; o.private_label = p[16];
  if (n >= 18) { o.has_analog_flags = true; o.analog_flags = p[17]; }
  return true;
}

bool decode_cmd20(const uint8_t* p, uint8_t n, Cmd20& o) {
  if (n < 32) return false;
  memcpy(o.long_tag, p, 32); o.long_tag[32] = 0;
  for (int i = 0; i < 32; i++) if ((uint8_t)o.long_tag[i] < 0x20 && o.long_tag[i] != 0) o.long_tag[i] = ' ';
  rtrim(o.long_tag); return true;
}

// -------------------------------------------------------------------- tablas
struct CodeText { uint16_t code; const char* text; };

// Tabla de unidades (HCF Common Table 2). Subconjunto verificado con manuales
// de fabricantes; si un código no aparece, mostrar el número. Verificar contra
// HCF_SPEC-183 si se amplía.
static const CodeText kUnits[] = {
  {1, "inH2O@68F"}, {2, "inHg"}, {3, "ftH2O@68F"}, {4, "mmH2O@68F"}, {5, "mmHg"}, {6, "psi"},
  {7, "bar"}, {8, "mbar"}, {9, "g/cm2"}, {10, "kg/cm2"}, {11, "Pa"}, {12, "kPa"}, {13, "torr"},
  {14, "atm"}, {15, "ft3/min"}, {16, "gal/min"}, {17, "L/min"}, {18, "ImpGal/min"}, {19, "m3/h"},
  {20, "ft/s"}, {21, "m/s"}, {22, "gal/s"}, {23, "Mgal/d"}, {24, "L/s"}, {25, "ML/d"}, {26, "ft3/s"},
  {27, "ft3/d"}, {28, "m3/s"}, {29, "m3/d"}, {30, "ImpGal/h"}, {31, "ImpGal/d"},
  {32, "degC"}, {33, "degF"}, {34, "degR"}, {35, "K"}, {36, "mV"}, {37, "ohm"}, {38, "Hz"},
  {39, "mA"}, {40, "gal"}, {41, "L"}, {42, "ImpGal"}, {43, "m3"}, {44, "ft"}, {45, "m"},
  {46, "bbl"}, {47, "in"}, {48, "cm"}, {49, "mm"}, {50, "min"}, {51, "s"}, {52, "h"}, {53, "d"},
  {54, "cSt"}, {55, "cP"}, {56, "umho"}, {57, "%"}, {58, "V"}, {59, "pH"}, {60, "g"}, {61, "kg"},
  {62, "t"}, {63, "lb"}, {64, "short ton"}, {65, "long ton"}, {66, "mS/cm"}, {67, "uS/cm"},
  {68, "N"}, {69, "N.m"}, {70, "g/s"}, {71, "g/min"}, {72, "g/h"}, {73, "kg/s"}, {74, "kg/min"},
  {75, "kg/h"}, {76, "kg/d"}, {77, "t/min"}, {78, "t/h"}, {79, "t/d"}, {80, "lb/s"}, {81, "lb/min"},
  {82, "lb/h"}, {83, "lb/d"}, {90, "SGU"}, {91, "g/cm3"}, {92, "kg/m3"}, {93, "lb/gal"},
  {94, "lb/ft3"}, {95, "g/mL"}, {96, "kg/L"}, {97, "g/L"},
  {145, "inH2O@60F"}, {237, "MPa"}, {238, "inH2O@4C"}, {239, "mmH2O@4C"},
  {250, "no usado"}, {251, "ninguna"}, {252, "desconocida"}, {253, "especial"},
};

// Fabricantes (ID de 8 bits; en HART 7 el ID es de 16 bits con MSB=0 para estos).
static const CodeText kMfr[] = {
  {0x01, "Acromag"}, {0x02, "Allen-Bradley"}, {0x03, "Ametek"}, {0x04, "Analog Devices"},
  {0x05, "ABB (Bailey)"}, {0x0A, "Brooks Instrument"}, {0x11, "Endress+Hauser"},
  {0x12, "ABB (Fischer&Porter)"}, {0x13, "Fisher Controls"}, {0x14, "Foxboro"}, {0x15, "Fuji"},
  {0x16, "ABB (Hartmann&Braun)"}, {0x17, "Honeywell"}, {0x1A, "ABB"}, {0x26, "Rosemount"},
  {0x2A, "Siemens"}, {0x2E, "Rosemount Analytical"}, {0x2F, "Metso"}, {0x30, "Flowserve"},
  {0x36, "Yamatake/Azbil"}, {0x37, "Yokogawa"}, {0x56, "Magnetrol"}, {0x57, "Metso/Valmet"},
  {0x61, "Knick"}, {0x62, "VEGA"},
};

static const CodeText kTransfer[] = {
  {0, "lineal"}, {1, "raiz cuadrada"}, {2, "raiz 3a potencia"}, {3, "raiz 5a potencia"},
  {4, "curva especial"}, {5, "cuadratica"}, {250, "no usado"}, {251, "ninguna"},
  {252, "desconocida"}, {253, "especial"},
};
static const CodeText kAlarm[] = {
  {0, "alta (upscale)"}, {1, "baja (downscale)"}, {250, "no usado"}, {251, "ninguna"},
  {252, "desconocida"}, {253, "especial"},
};
static const CodeText kWp[] = {
  {0, "no protegido"}, {1, "protegido contra escritura"}, {250, "no usado"}, {251, "ninguno"},
  {252, "desconocido"}, {253, "especial"},
};
static const CodeText kRc[] = {
  {0, "OK"}, {1, "indefinido"}, {2, "seleccion invalida"}, {3, "parametro demasiado grande"},
  {4, "parametro demasiado pequeno"}, {5, "muy pocos bytes de datos"},
  {6, "error especifico del equipo"}, {7, "en modo protegido contra escritura"},
  {8, "advertencia (ver manual del comando)"}, {16, "acceso restringido"},
  {32, "equipo ocupado"}, {33, "respuesta diferida iniciada"}, {34, "respuesta diferida en curso"},
  {35, "respuesta diferida muerta"}, {36, "conflicto de respuesta diferida"},
  {64, "comando no implementado"},
};

template <size_t N>
static const char* lookup(const CodeText (&t)[N], uint16_t code) {
  for (size_t i = 0; i < N; i++) if (t[i].code == code) return t[i].text;
  return nullptr;
}

const char* unit_text(uint8_t c)              { return lookup(kUnits, c); }
const char* manufacturer_text(uint16_t id)    { return lookup(kMfr, id); }
const char* transfer_function_text(uint8_t c) { return lookup(kTransfer, c); }
const char* alarm_selection_text(uint8_t c)   { return lookup(kAlarm, c); }
const char* write_protect_text(uint8_t c)     { return lookup(kWp, c); }
const char* response_code_text(uint8_t rc) {
  if (rc & 0x80) return "error de comunicacion (ver bits)";
  const char* t = lookup(kRc, rc);
  return t ? t : "codigo especifico del comando (ver manual)";
}

static void append(char* out, size_t max, const char* s) {
  size_t n = strlen(out);
  if (n && n + 2 < max) { out[n++] = ','; out[n++] = ' '; out[n] = 0; }
  strncat(out, s, max - strlen(out) - 1);
}

void comm_error_text(uint8_t rc, char* out, size_t max) {
  out[0] = 0;
  if (!(rc & 0x80)) return;
  if (rc & 0x40) append(out, max, "paridad vertical");
  if (rc & 0x20) append(out, max, "overrun");
  if (rc & 0x10) append(out, max, "framing");
  if (rc & 0x08) append(out, max, "checksum (paridad longitudinal)");
  if (rc & 0x02) append(out, max, "buffer lleno");
}

void device_status_text(uint8_t st, char* out, size_t max) {
  out[0] = 0;
  if (st & 0x80) append(out, max, "FALLA DEL EQUIPO");
  if (st & 0x40) append(out, max, "configuracion cambiada");
  if (st & 0x20) append(out, max, "arranque en frio");
  if (st & 0x10) append(out, max, "mas estado disponible (cmd 48)");
  if (st & 0x08) append(out, max, "corriente de lazo FIJA");
  if (st & 0x04) append(out, max, "corriente de lazo saturada");
  if (st & 0x02) append(out, max, "variable no primaria fuera de limites");
  if (st & 0x01) append(out, max, "PV fuera de limites");
  if (!out[0]) strncpy(out, "OK", max);
}

}  // namespace hart

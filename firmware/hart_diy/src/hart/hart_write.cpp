// hart_write.cpp — ver hart_write.h
#include "hart_write.h"
#include "hart_app.h"
#include <string.h>
#include <math.h>

namespace hart {

// ------------------------------------------------------------------ texto
static int map_utf8_es(const unsigned char* s, char* out) {
  // Devuelve cuántos bytes consumió (0 = no representable). out = carácter empaquetable.
  unsigned char c = s[0];
  if (c >= 0x20 && c <= 0x5F) { *out = (char)c; return 1; }
  if (c >= 'a' && c <= 'z') { *out = (char)(c - 32); return 1; }
  switch (c) {
    case '{': *out = '['; return 1;
    case '}': *out = ']'; return 1;
    case '~': *out = '-'; return 1;
    case '`': *out = '\''; return 1;
    case '|': *out = '/'; return 1;
  }
  if (c == 0xC3 && s[1]) {
    switch (s[1]) {
      case 0x81: case 0xA1: case 0x80: case 0xA0: *out = 'A'; return 2;   // Á á À à
      case 0x89: case 0xA9: case 0x88: case 0xA8: *out = 'E'; return 2;   // É é È è
      case 0x8D: case 0xAD: *out = 'I'; return 2;                         // Í í
      case 0x93: case 0xB3: *out = 'O'; return 2;                         // Ó ó
      case 0x9A: case 0xBA: case 0x9C: case 0xBC: *out = 'U'; return 2;   // Ú ú Ü ü
      case 0x91: case 0xB1: *out = 'N'; return 2;                         // Ñ ñ
    }
  }
  if (c == 0xC2 && s[1]) {
    if (s[1] == 0xBF) { *out = '?'; return 2; }   // ¿
    if (s[1] == 0xA1) { *out = '!'; return 2; }   // ¡
  }
  return 0;
}

bool sanitize_packed(const char* in, char* out, size_t max_chars) {
  const unsigned char* s = (const unsigned char*)in;
  size_t n = 0;
  while (*s) {
    char ch = ' ';
    int used = map_utf8_es(s, &ch);
    if (!used || n >= max_chars) return false;
    out[n++] = ch;
    s += used;
  }
  out[n] = 0;
  return true;
}

int utf8_to_latin1(const char* in, uint8_t* out, size_t max_bytes) {
  const unsigned char* s = (const unsigned char*)in;
  size_t n = 0;
  while (*s) {
    uint8_t v;
    if (*s >= 0x20 && *s <= 0x7E) { v = *s; s += 1; }
    else if ((*s == 0xC2 || *s == 0xC3) && s[1] >= 0x80 && s[1] <= 0xBF) {
      v = (uint8_t)(((*s & 0x03) << 6) | (s[1] & 0x3F));
      if (v < 0xA0) return -1;            // controles C1: no
      s += 2;
    } else return -1;
    if (n >= max_bytes) return -1;
    out[n++] = v;
  }
  return (int)n;
}

static bool finite(float v) { return v == v && fabsf(v) < 3.0e38f; }

static void put_u24(uint8_t* p, uint32_t v) { p[0] = (uint8_t)(v >> 16); p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)v; }

// --------------------------------------------------------------- peticiones
bool req_write_message(const char* msg, WriteRequest& r) {
  char s[33];
  if (!sanitize_packed(msg, s, 32)) return false;
  WriteRequest q; q.cmd = CMD_WRITE_MESSAGE; q.len = 24;
  pack_ascii(s, q.data, 24);
  r = q; return true;
}

bool req_write_tag_desc_date(const char* tag, const char* desc, uint8_t day, uint8_t month,
                             uint16_t year, WriteRequest& r) {
  char t[9], d[17];
  if (!sanitize_packed(tag, t, 8) || !sanitize_packed(desc, d, 16)) return false;
  if (day < 1 || day > 31 || month < 1 || month > 12 || year < 1900 || year > 2155) return false;
  WriteRequest q; q.cmd = CMD_WRITE_TAG_DESC_DATE; q.len = 21;
  pack_ascii(t, q.data, 6);
  pack_ascii(d, q.data + 6, 12);
  q.data[18] = day; q.data[19] = month; q.data[20] = (uint8_t)(year - 1900);
  r = q; return true;
}

bool req_write_final_assembly(uint32_t number, WriteRequest& r) {
  if (number > 0xFFFFFFu) return false;
  WriteRequest q; q.cmd = CMD_WRITE_FINAL_ASSEMBLY; q.len = 3; put_u24(q.data, number);
  r = q; return true;
}

bool req_write_long_tag(const char* tag, WriteRequest& r) {
  WriteRequest q; q.cmd = CMD_WRITE_LONG_TAG; q.len = 32;
  int n = utf8_to_latin1(tag, q.data, 32);
  if (n < 0) return false;
  for (int i = n; i < 32; i++) q.data[i] = 0;     // relleno con NUL (cadenas Latin-1)
  r = q; return true;
}

bool req_write_damping(float s, WriteRequest& r) {
  if (!finite(s) || s < 0.0f || s > 3600.0f) return false;
  WriteRequest q; q.cmd = CMD_WRITE_PV_DAMPING; q.len = 4; put_be_float(q.data, s);
  r = q; return true;
}

bool req_write_range(uint8_t units, float urv, float lrv, WriteRequest& r) {
  if (!finite(urv) || !finite(lrv) || urv == lrv) return false;
  WriteRequest q; q.cmd = CMD_WRITE_PV_RANGE; q.len = 9;
  q.data[0] = units; put_be_float(q.data + 1, urv); put_be_float(q.data + 5, lrv);
  r = q; return true;
}

bool req_write_pv_units(uint8_t units, WriteRequest& r) {
  if (units >= 250) return false;                  // 250..253: no son unidades reales
  WriteRequest q; q.cmd = CMD_WRITE_PV_UNITS; q.len = 1; q.data[0] = units;
  r = q; return true;
}

bool req_write_transfer_fn(uint8_t code, WriteRequest& r) {
  WriteRequest q; q.cmd = CMD_WRITE_PV_TRANSFER_FN; q.len = 1; q.data[0] = code;
  r = q; return true;
}

bool req_write_sensor_serial(uint32_t serial, WriteRequest& r) {
  if (serial > 0xFFFFFFu) return false;
  WriteRequest q; q.cmd = CMD_WRITE_PV_SENSOR_SERIAL; q.len = 3; put_u24(q.data, serial);
  r = q; return true;
}

bool req_write_resp_preambles(uint8_t n, WriteRequest& r) {
  if (n < 5 || n > 20) return false;
  WriteRequest q; q.cmd = CMD_WRITE_RESP_PREAMBLES; q.len = 1; q.data[0] = n;
  r = q; return true;
}

bool req_fixed_current(float ma, WriteRequest& r) {
  if (!finite(ma)) return false;
  if (ma != 0.0f && (ma < 3.5f || ma > 23.0f)) return false;
  WriteRequest q; q.cmd = CMD_FIXED_CURRENT; q.len = 4; put_be_float(q.data, ma);
  r = q; return true;
}

bool req_trim_current(bool gain, float m, WriteRequest& r) {
  if (!finite(m)) return false;
  if (!gain && (m < 3.0f || m > 5.0f)) return false;      // ajuste de cero: cerca de 4 mA
  if (gain && (m < 18.0f || m > 22.0f)) return false;     // ajuste de ganancia: cerca de 20 mA
  WriteRequest q; q.cmd = gain ? CMD_TRIM_CURRENT_GAIN : CMD_TRIM_CURRENT_ZERO; q.len = 4;
  put_be_float(q.data, m);
  r = q; return true;
}

bool req_write_polling_address(uint8_t addr, uint8_t rev, bool loop_on, WriteRequest& r) {
  WriteRequest q; q.cmd = CMD_WRITE_POLLING_ADDRESS;
  if (rev >= 6) {
    if (addr > 63) return false;
    q.len = 2; q.data[0] = addr; q.data[1] = loop_on ? 1 : 0;
  } else {
    if (addr > 15) return false;                  // HART 5: dirección != 0 => 4 mA fijos
    q.len = 1; q.data[0] = addr;
  }
  r = q; return true;
}

bool req_reset_config_flag(uint8_t rev, uint16_t counter, WriteRequest& r) {
  WriteRequest q; q.cmd = CMD_RESET_CONFIG_FLAG;
  if (rev >= 7) { q.len = 2; q.data[0] = (uint8_t)(counter >> 8); q.data[1] = (uint8_t)counter; }
  else { q.len = 0; q.echo_expected = false; }
  r = q; return true;
}

bool req_no_data(uint8_t cmd, WriteRequest& r) {
  if (cmd != CMD_SET_PV_URV && cmd != CMD_SET_PV_LRV && cmd != CMD_SELF_TEST &&
      cmd != CMD_DEVICE_RESET && cmd != CMD_SET_PV_ZERO) return false;
  WriteRequest q; q.cmd = cmd; q.len = 0; q.echo_expected = false;
  r = q; return true;
}

int expected_request_len(uint8_t cmd, uint8_t rev) {
  switch (cmd) {
    case 6:  return rev >= 6 ? 2 : 1;
    case 17: return 24;
    case 18: return 21;
    case 19: case 49: return 3;
    case 22: return 32;
    case 34: case 40: case 45: case 46: return 4;
    case 35: return 9;
    case 36: case 37: case 41: case 42: case 43: return 0;
    case 38: return rev >= 7 ? 2 : 0;
    case 44: case 47: case 59: return 1;
  }
  return -1;
}

bool is_read_command(uint8_t c) {
  switch (c) {
    // universales: identificación, variables, TAG/descriptor, rango, mensaje, TAG largo
    case 0: case 1: case 2: case 3: case 7: case 8: case 9: case 11: case 12: case 13:
    case 14: case 15: case 16: case 20: case 21:
    // práctica común: variables del equipo, estado adicional, asignaciones, canales, estado
    // del bloqueo, estadísticas y configuración de burst (solo lectura)
    case 33: case 48: case 50: case 54: case 57: case 60: case 62: case 63: case 70: case 74:
    case 76: case 80: case 81: case 84: case 86: case 94: case 95: case 105: case 115:
      return true;
  }
  return false;
}

bool is_write_command(uint8_t c) { return !is_read_command(c); }

bool is_known_write_command(uint8_t c) { return expected_request_len(c, 7) >= 0; }

const char* write_command_name(uint8_t c) {
  switch (c) {
    case 6:  return "Escribir direccion de sondeo";
    case 17: return "Escribir mensaje";
    case 18: return "Escribir TAG, descriptor y fecha";
    case 19: return "Escribir numero de ensamble final";
    case 22: return "Escribir TAG largo";
    case 34: return "Escribir amortiguamiento de la PV";
    case 35: return "Escribir rango de la PV (LRV/URV)";
    case 36: return "Fijar URV = proceso actual";
    case 37: return "Fijar LRV = proceso actual";
    case 38: return "Borrar bandera de configuracion cambiada";
    case 40: return "Entrar/salir de corriente fija";
    case 41: return "Autoprueba del equipo";
    case 42: return "Reiniciar el equipo";
    case 43: return "Ajuste de cero de la PV";
    case 44: return "Escribir unidades de la PV";
    case 45: return "Ajuste de cero del lazo (4 mA)";
    case 46: return "Ajuste de ganancia del lazo (20 mA)";
    case 47: return "Escribir funcion de transferencia";
    case 49: return "Escribir numero de serie del sensor";
    case 59: return "Escribir preambulos de respuesta";
  }
  return (c >= 128 && c <= 253) ? "Comando especifico del fabricante" : "Comando desconocido";
}

// -------------------------------------------------------------- respuestas
RcClass classify_rc(uint8_t cmd, uint8_t rc) {
  if (rc & 0x80) return RcClass::COMM_ERROR;
  if (rc == 0) return RcClass::OK;
  if (rc == 32 || rc == 33 || rc == 34) return RcClass::BUSY;
  if (rc == 8) return RcClass::WARNING;
  if (rc == 14 && (cmd == 35 || cmd == 36 || cmd == 37)) return RcClass::WARNING;
  return RcClass::ERROR;
}

const char* write_rc_text(uint8_t cmd, uint8_t rc) {
  if (rc & 0x80) return "error de comunicacion: el equipo recibio mal la trama";
  switch (cmd) {
    case 35:
      switch (rc) {
        case 9:  return "LRV demasiado alto";
        case 10: return "LRV demasiado bajo";
        case 11: return "URV demasiado alto";
        case 12: return "URV demasiado bajo";
        case 13: return "URV y LRV fuera de los limites del sensor";
        case 14: return "aviso: span menor al minimo (se acepto, con menos precision)";
        case 18: return "codigo de unidades invalido";
        case 29: return "span invalido";
      }
      break;
    case 36: case 37: case 43:
      switch (rc) {
        case 9:  return "el proceso aplicado es demasiado alto";
        case 10: return "el proceso aplicado es demasiado bajo";
        case 14: return "aviso: el span resultante es menor al minimo";
      }
      break;
    case 40:
      if (rc == 11) return "equipo en multidrop: no puede fijar la corriente";
      break;
    case 45: case 46:
      if (rc == 9)  return "el equipo no esta en corriente fija (manda el cmd 40 antes)";
      if (rc == 11) return "equipo en multidrop: no hay salida 4-20 mA que ajustar";
      break;
    case 6:
      if (rc == 12) return "modo de corriente de lazo invalido";
      break;
    case 38:
      if (rc == 9) return "el contador de cambios de configuracion no coincide";
      break;
    case 44:
      if (rc == 12 || rc == 2) return "unidades no validas para este equipo";
      break;
  }
  switch (rc) {
    case 2:  return "seleccion invalida";
    case 3:  return "valor demasiado grande";
    case 4:  return "valor demasiado pequeno";
    case 5:  return "faltan bytes de datos";
    case 6:  return "error especifico del equipo";
    case 7:  return "equipo protegido contra escritura";
    case 8:  return "aviso: se ajusto al valor posible mas cercano";
    case 16: return "acceso restringido (bloqueado localmente o por otro maestro)";
    case 32: return "equipo ocupado: reintentar";
    case 64: return "comando no implementado por este equipo";
  }
  return response_code_text(rc);
}

static bool fclose_enough(float a, float b, float rel) {
  float m = fmaxf(fabsf(a), fabsf(b));
  return fabsf(a - b) <= fmaxf(1e-4f, rel * m);
}

bool echo_matches(const WriteRequest& q, const uint8_t* p, uint8_t n, float rel) {
  if (!q.echo_expected || q.len == 0) return true;
  if (n < q.len) return false;
  switch (q.cmd) {
    case 34: case 40: case 45: case 46:
      return fclose_enough(be_float(p), be_float(q.data), rel);
    case 35:
      return p[0] == q.data[0] && fclose_enough(be_float(p + 1), be_float(q.data + 1), rel) &&
             fclose_enough(be_float(p + 5), be_float(q.data + 5), rel);
  }
  return memcmp(p, q.data, q.len) == 0;
}

}  // namespace hart

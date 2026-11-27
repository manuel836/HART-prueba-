// json_out.cpp — ver json_out.h
#include "json_out.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace app {

JsonOut::JsonOut(char* buf, size_t cap) : buf_(buf), cap_(cap) {
  if (cap_) buf_[0] = '\0';
  first_[0] = true;
}

void JsonOut::put_(char c) {
  if (overflow_ || n_ + 1 >= cap_) { overflow_ = true; return; }
  buf_[n_++] = c;
  buf_[n_] = '\0';
}

void JsonOut::puts_(const char* s) { while (*s) put_(*s++); }

void JsonOut::sep_() {
  if (after_key_) { after_key_ = false; return; }   // el valor va justo después de "clave":
  if (!first_[depth_]) put_(',');
  first_[depth_] = false;
}

void JsonOut::push_(bool is_obj) {
  sep_();
  put_(is_obj ? '{' : '[');
  if (depth_ >= MAX_DEPTH) { overflow_ = true; return; }
  first_[++depth_] = true;
}

void JsonOut::pop_() {
  if (depth_ == 0) { overflow_ = true; return; }
  depth_--;
}

JsonOut& JsonOut::begin_obj() { push_(true); return *this; }
JsonOut& JsonOut::end_obj() { pop_(); put_('}'); return *this; }
JsonOut& JsonOut::begin_arr() { push_(false); return *this; }
JsonOut& JsonOut::end_arr() { pop_(); put_(']'); return *this; }

JsonOut& JsonOut::key(const char* k) {
  sep_();
  after_key_ = false;
  put_('"');
  puts_(k);              // las claves son nuestras: sin caracteres especiales
  puts_("\":");
  after_key_ = true;
  return *this;
}

void JsonOut::esc_char_(uint32_t cp) {
  char t[8];
  switch (cp) {
    case '"': puts_("\\\""); return;
    case '\\': puts_("\\\\"); return;
    case '\n': puts_("\\n"); return;
    case '\r': puts_("\\r"); return;
    case '\t': puts_("\\t"); return;
  }
  if (cp < 0x20) { snprintf(t, sizeof t, "\\u%04X", (unsigned)cp); puts_(t); return; }
  if (cp < 0x80) { put_((char)cp); return; }
  if (cp < 0x800) {
    put_((char)(0xC0 | (cp >> 6)));
    put_((char)(0x80 | (cp & 0x3F)));
  } else if (cp < 0x10000) {
    put_((char)(0xE0 | (cp >> 12)));
    put_((char)(0x80 | ((cp >> 6) & 0x3F)));
    put_((char)(0x80 | (cp & 0x3F)));
  } else {
    put_((char)(0xF0 | (cp >> 18)));
    put_((char)(0x80 | ((cp >> 12) & 0x3F)));
    put_((char)(0x80 | ((cp >> 6) & 0x3F)));
    put_((char)(0x80 | (cp & 0x3F)));
  }
}

JsonOut& JsonOut::str(const char* s) {
  sep_();
  put_('"');
  const unsigned char* p = (const unsigned char*)(s ? s : "");
  while (*p) {
    unsigned char c = *p;
    if (c < 0x80) { esc_char_(c); p++; continue; }
    // UTF-8: valida la secuencia completa; si no es válida, '?' y se avanza un byte
    int len = (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 0;
    uint32_t cp = len == 2 ? (c & 0x1Fu) : len == 3 ? (c & 0x0Fu) : (c & 0x07u);
    bool good = len > 0;
    for (int i = 1; good && i < len; i++) {
      if ((p[i] & 0xC0) != 0x80) good = false;
      else cp = (cp << 6) | (p[i] & 0x3Fu);
    }
    if (good && ((len == 2 && cp < 0x80) || (len == 3 && cp < 0x800) || (len == 4 && (cp < 0x10000 || cp > 0x10FFFF)) ||
                 (cp >= 0xD800 && cp <= 0xDFFF)))
      good = false;
    if (!good) { put_('?'); p++; continue; }
    esc_char_(cp);
    p += len;
  }
  put_('"');
  return *this;
}

JsonOut& JsonOut::str_latin1(const char* s) {
  sep_();
  put_('"');
  for (const unsigned char* p = (const unsigned char*)(s ? s : ""); *p; p++) esc_char_(*p);
  put_('"');
  return *this;
}

JsonOut& JsonOut::num(double v) {
  if (isnan(v) || isinf(v)) return null();
  sep_();
  char t[32];
  snprintf(t, sizeof t, "%.7g", v);
  puts_(t);
  return *this;
}

JsonOut& JsonOut::num(double v, int decimals) {
  if (isnan(v) || isinf(v)) return null();
  sep_();
  char t[40];
  if (decimals < 0) decimals = 0;
  if (decimals > 9) decimals = 9;
  if (fabs(v) >= 1e15) snprintf(t, sizeof t, "%.7g", v);
  else snprintf(t, sizeof t, "%.*f", decimals, v);
  if (strcmp(t, "-0") == 0 || (t[0] == '-' && strspn(t + 1, "0.") == strlen(t + 1))) memmove(t, t + 1, strlen(t));
  puts_(t);
  return *this;
}

JsonOut& JsonOut::integer(long v) {
  sep_();
  char t[24];
  snprintf(t, sizeof t, "%ld", v);
  puts_(t);
  return *this;
}

JsonOut& JsonOut::boolean(bool v) { sep_(); puts_(v ? "true" : "false"); return *this; }
JsonOut& JsonOut::null() { sep_(); puts_("null"); return *this; }
JsonOut& JsonOut::raw(const char* s) { sep_(); puts_(s); return *this; }

// ------------------------------------------------------------ consulta y cuerpo
bool query_get(const char* q, const char* key, char* out, size_t max) {
  if (!q || !key || !max) return false;
  size_t kl = strlen(key);
  const char* p = q;
  if (*p == '?') p++;
  while (*p) {
    const char* amp = strchr(p, '&');
    size_t len = amp ? (size_t)(amp - p) : strlen(p);
    if (len > kl && strncmp(p, key, kl) == 0 && p[kl] == '=') {
      size_t vl = len - kl - 1;
      if (vl + 1 > max) return false;
      memcpy(out, p + kl + 1, vl);
      out[vl] = '\0';
      return true;
    }
    if (len == kl && strncmp(p, key, kl) == 0) { out[0] = '\0'; return true; }
    if (!amp) break;
    p = amp + 1;
  }
  return false;
}

static bool parse_u32(const char* s, uint32_t max_value, uint32_t& out) {
  if (!s || !*s) return false;
  uint64_t v = 0;
  for (const char* p = s; *p; p++) {
    if (*p < '0' || *p > '9') return false;
    v = v * 10 + (uint64_t)(*p - '0');
    if (v > max_value) return false;
  }
  out = (uint32_t)v;
  return true;
}

bool query_get_uint(const char* q, const char* key, uint32_t max_value, uint32_t& out) {
  char t[16];
  return query_get(q, key, t, sizeof t) && parse_u32(t, max_value, out);
}

// Busca "key" seguido de ':' en el cuerpo y devuelve el inicio del valor
static const char* body_value(const char* body, const char* key) {
  if (!body || !key) return nullptr;
  size_t kl = strlen(key);
  for (const char* p = strchr(body, '"'); p; p = strchr(p + 1, '"')) {
    if (strncmp(p + 1, key, kl) != 0 || p[1 + kl] != '"') continue;
    const char* v = p + 2 + kl;
    while (*v == ' ' || *v == '\t' || *v == '\r' || *v == '\n') v++;
    if (*v != ':') continue;
    v++;
    while (*v == ' ' || *v == '\t' || *v == '\r' || *v == '\n') v++;
    return v;
  }
  return nullptr;
}

bool body_get_bool(const char* body, const char* key, bool& out) {
  const char* v = body_value(body, key);
  if (!v) return false;
  if (strncmp(v, "true", 4) == 0) { out = true; return true; }
  if (strncmp(v, "false", 5) == 0) { out = false; return true; }
  return false;
}

bool body_get_text(const char* body, const char* key, char* out, size_t max) {
  const char* v = body_value(body, key);
  if (!v || !max) return false;
  size_t k = 0;
  if (*v != '"') {                         // número, true, false
    while (v[k] && v[k] != ',' && v[k] != '}' && v[k] != ']' && v[k] != ' ' && v[k] != '\r' && v[k] != '\n') {
      if (k + 1 >= max) return false;
      out[k] = v[k];
      k++;
    }
    out[k] = '\0';
    return k > 0;
  }
  for (const char* p = v + 1; *p; p++) {
    char c = *p;
    if (c == '"') { out[k] = '\0'; return true; }
    if (c == '\\') {
      p++;
      switch (*p) {
        case '"': c = '"'; break;
        case '\\': c = '\\'; break;
        case '/': c = '/'; break;
        case 'n': c = '\n'; break;
        case 't': c = '\t'; break;
        case 'u': {
          unsigned cp = 0;
          for (int i = 0; i < 4; i++) {
            char h = *++p;
            int d = h >= '0' && h <= '9' ? h - '0' : h >= 'a' && h <= 'f' ? h - 'a' + 10 : h >= 'A' && h <= 'F' ? h - 'A' + 10 : -1;
            if (d < 0) return false;
            cp = cp * 16 + (unsigned)d;
          }
          if (cp == 0 || cp > 0x7F) return false;
          c = (char)cp;
          break;
        }
        default: return false;
      }
    }
    if (k + 1 >= max) return false;
    out[k++] = c;
  }
  return false;                            // cadena sin cerrar
}

bool body_get_float(const char* body, const char* key, float& out) {
  char t[32];
  if (!body_get_text(body, key, t, sizeof t)) return false;
  char* end = nullptr;
  double d = strtod(t, &end);
  if (end == t || *end != '\0' || !isfinite(d)) return false;
  out = (float)d;
  return true;
}

bool body_get_uint(const char* body, const char* key, uint32_t max_value, uint32_t& out) {
  const char* v = body_value(body, key);
  if (!v) return false;
  char t[16];
  size_t k = 0;
  while (v[k] >= '0' && v[k] <= '9' && k + 1 < sizeof t) { t[k] = v[k]; k++; }
  t[k] = '\0';
  if (v[k] >= '0' && v[k] <= '9') return false;   // demasiado largo
  return parse_u32(t, max_value, out);
}

}  // namespace app

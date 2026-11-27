// json_out.h — Escritor de JSON sobre un búfer fijo (sin memoria dinámica), para la API.
//
//   JsonOut j(buf, sizeof buf);
//   j.begin_obj().key("ma").num(12.04, 3).key("tag").str("PT-101").end_obj();
//   if (!j.ok()) ... // no cupo
//
// Las comas las pone solo. Los textos se escapan; los bytes que no son UTF-8 válido salen
// como '?', y str_latin1() convierte ISO Latin-1 (TAG largo HART) a UTF-8. NaN e
// infinito salen como null (HART usa NaN = "valor no disponible").
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace app {

class JsonOut {
public:
  JsonOut(char* buf, size_t cap);

  JsonOut& begin_obj();
  JsonOut& end_obj();
  JsonOut& begin_arr();
  JsonOut& end_arr();
  JsonOut& key(const char* k);
  JsonOut& str(const char* s);            // UTF-8
  JsonOut& str_latin1(const char* s);     // ISO Latin-1 -> UTF-8
  JsonOut& num(double v);                 // %.7g
  JsonOut& num(double v, int decimals);   // %.Nf
  JsonOut& integer(long v);
  JsonOut& boolean(bool v);
  JsonOut& null();
  JsonOut& raw(const char* s);            // texto ya en JSON (sin validar)

  bool ok() const { return !overflow_ && depth_ == 0; }
  bool overflow() const { return overflow_; }
  size_t len() const { return n_; }
  const char* c_str() const { return buf_; }

private:
  void put_(char c);
  void puts_(const char* s);
  void sep_();            // coma antes de un valor o clave, si hace falta
  void push_(bool is_obj);
  void pop_();
  void esc_char_(uint32_t cp);   // escribe un punto de código ya validado

  char* buf_;
  size_t cap_, n_ = 0;
  bool overflow_ = false;
  static const int MAX_DEPTH = 10;
  uint8_t depth_ = 0;
  bool first_[MAX_DEPTH + 1];
  bool after_key_ = false;
};

// Utilidades para la API: valores de la consulta (?addr=3&fmt=csv) y del cuerpo JSON
// ({"on":true,"max":15}). Buscan la clave de primer nivel; no son un parser completo.
bool query_get(const char* query, const char* key, char* out, size_t max);
bool query_get_uint(const char* query, const char* key, uint32_t max_value, uint32_t& out);
bool body_get_bool(const char* body, const char* key, bool& out);
bool body_get_uint(const char* body, const char* key, uint32_t max_value, uint32_t& out);
bool body_get_float(const char* body, const char* key, float& out);
// El valor como texto: el contenido de una cadena JSON (con \" \\ \/ \n \t y \u00XX
// ASCII resueltos) o el número / true / false tal cual. false si no está, si no cabe o si
// trae caracteres fuera de ASCII escapados.
bool body_get_text(const char* body, const char* key, char* out, size_t max);

}  // namespace app

// kv_archivo.cpp — KvStore de la placa virtual (equivalente a NVS en el ESP32)
#include <cstdlib>
#include <cstring>
#include <fstream>
#include "hal_sim.h"
#include "json_mini.h"

namespace sim {

static bool es_numero(const std::string& s) {
  if (s.empty()) return false;
  char* end = nullptr;
  std::strtod(s.c_str(), &end);
  return end && *end == '\0';
}

KvArchivo::KvArchivo(const std::string& ruta) : ruta_(ruta) {
  if (ruta_.empty()) return;
  std::ifstream f(ruta_);
  if (!f) return;   // todavía no existe: se crea en el primer commit()
  JsonPlano j;
  std::string err;
  if (!j.cargar(ruta_, err)) { error = err; return; }
  for (const auto& kv : j.valores()) m_[kv.first] = Valor{kv.second, !es_numero(kv.second)};
}

bool KvArchivo::get_float(const char* key, float& v) {
  auto it = m_.find(key);
  if (it == m_.end() || !es_numero(it->second.txt)) return false;
  v = std::strtof(it->second.txt.c_str(), nullptr);
  return true;
}

bool KvArchivo::set_float(const char* key, float v) {
  if (std::strlen(key) > 15) return false;   // mismo límite que NVS
  char b[40];
  std::snprintf(b, sizeof b, "%.9g", (double)v);
  m_[key] = Valor{b, false};
  return true;
}

bool KvArchivo::get_int(const char* key, int32_t& v) {
  auto it = m_.find(key);
  if (it == m_.end() || !es_numero(it->second.txt)) return false;
  v = (int32_t)std::strtol(it->second.txt.c_str(), nullptr, 10);
  return true;
}

bool KvArchivo::set_int(const char* key, int32_t v) {
  if (std::strlen(key) > 15) return false;
  m_[key] = Valor{std::to_string(v), false};
  return true;
}

bool KvArchivo::get_str(const char* key, char* out, size_t n) {
  auto it = m_.find(key);
  if (it == m_.end() || n == 0) return false;
  std::strncpy(out, it->second.txt.c_str(), n - 1);
  out[n - 1] = '\0';
  return true;
}

bool KvArchivo::set_str(const char* key, const char* v) {
  if (std::strlen(key) > 15) return false;
  m_[key] = Valor{v, true};
  return true;
}

bool KvArchivo::erase(const char* key) {
  m_.erase(key);
  return true;
}

bool KvArchivo::commit() {
  if (ruta_.empty()) return true;   // solo memoria
  std::ofstream f(ruta_, std::ios::trunc);
  if (!f) return false;
  f << "{\n";
  size_t i = 0;
  for (const auto& kv : m_) {
    f << "  \"" << json_escapar(kv.first) << "\": ";
    if (kv.second.es_texto) f << '"' << json_escapar(kv.second.txt) << '"';
    else f << kv.second.txt;
    f << (++i < m_.size() ? ",\n" : "\n");
  }
  f << "}\n";
  return (bool)f;
}

}  // namespace sim

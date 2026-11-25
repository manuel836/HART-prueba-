// kv_store.h — Almacén de ajustes y calibraciones que sobrevive a un reinicio.
// ESP32: NVS (Preferences). Placa virtual: archivo JSON (o memoria).
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace hal {

struct KvStore {
  virtual ~KvStore() {}
  // Claves de hasta 15 caracteres (límite de NVS). get_* devuelve false si no existe.
  virtual bool get_float(const char* key, float& v) = 0;
  virtual bool set_float(const char* key, float v) = 0;
  virtual bool get_int(const char* key, int32_t& v) = 0;
  virtual bool set_int(const char* key, int32_t v) = 0;
  virtual bool get_str(const char* key, char* out, size_t n) = 0;
  virtual bool set_str(const char* key, const char* v) = 0;
  virtual bool erase(const char* key) = 0;
  virtual bool commit() = 0;   // asegura que lo escrito quede guardado
};

}  // namespace hal

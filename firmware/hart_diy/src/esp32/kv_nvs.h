// kv_nvs.h — hal::KvStore sobre NVS (Preferences), espacio "hartdiy" (S6). Ajustes y
// calibración sobreviven al reinicio, igual que el archivo de --kv en la placa virtual.
#pragma once
#if defined(ARDUINO_ARCH_ESP32)
#include <Preferences.h>
#include "../hal/kv_store.h"

namespace esp32hw {

class KvNvs : public hal::KvStore {
public:
  bool begin();                       // false: NVS no arrancó (la App sigue con los de fábrica)
  bool get_float(const char* key, float& v) override;
  bool set_float(const char* key, float v) override;
  bool get_int(const char* key, int32_t& v) override;
  bool set_int(const char* key, int32_t v) override;
  bool get_str(const char* key, char* out, size_t n) override;
  bool set_str(const char* key, const char* v) override;
  bool erase(const char* key) override;
  bool commit() override { return ok_; }   // Preferences guarda en cada put

  // Escribir en flash detiene las ISR que no están en IRAM (la del GPTimer del TX no lo está
  // en este core: CONFIG_GPTIMER_ISR_IRAM_SAFE apagado). Con esto, cada escritura espera a que
  // termine la trama en el aire (hasta 0.6 s) para no cortarla.
  void set_tx_guard(bool (*tx_busy)(void*), void* ctx) { busy_ = tx_busy; busy_ctx_ = ctx; }

private:
  void wait_tx_();
  Preferences p_;
  bool ok_ = false;
  bool (*busy_)(void*) = nullptr;
  void* busy_ctx_ = nullptr;
};

}  // namespace esp32hw
#endif

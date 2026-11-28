// kv_nvs.cpp — ver kv_nvs.h
#if defined(ARDUINO_ARCH_ESP32)
#include "kv_nvs.h"
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace esp32hw {

void KvNvs::wait_tx_() {
  for (int i = 0; i < 60 && busy_ && busy_(busy_ctx_); i++) vTaskDelay(pdMS_TO_TICKS(10));
}

bool KvNvs::begin() {
  ok_ = p_.begin("hartdiy", false);
  return ok_;
}

bool KvNvs::get_float(const char* key, float& v) {
  if (!ok_ || !p_.isKey(key)) return false;
  v = p_.getFloat(key, 0.0f);
  return true;
}

bool KvNvs::set_float(const char* key, float v) {
  if (!ok_) return false;
  wait_tx_();
  return p_.putFloat(key, v) == sizeof(float);
}

bool KvNvs::get_int(const char* key, int32_t& v) {
  if (!ok_ || !p_.isKey(key)) return false;
  v = p_.getInt(key, 0);
  return true;
}

bool KvNvs::set_int(const char* key, int32_t v) {
  if (!ok_) return false;
  wait_tx_();
  return p_.putInt(key, v) == sizeof(int32_t);
}

bool KvNvs::get_str(const char* key, char* out, size_t n) {
  if (!ok_ || n == 0 || !p_.isKey(key)) return false;
  size_t len = p_.getStringLength(key);    // incluye el '\0'
  if (len == 0 || len > n) return false;
  return p_.getString(key, out, n) > 0;
}

bool KvNvs::set_str(const char* key, const char* v) {
  if (!ok_ || !v) return false;
  wait_tx_();
  return p_.putString(key, v) == strlen(v);
}

bool KvNvs::erase(const char* key) {
  if (!ok_) return false;
  if (!p_.isKey(key)) return true;
  wait_tx_();
  return p_.remove(key);
}

}  // namespace esp32hw
#endif

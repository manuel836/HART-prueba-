// worker_freertos.cpp — ver worker_freertos.h
#if defined(ARDUINO_ARCH_ESP32)
#include "worker_freertos.h"

namespace esp32hw {

bool WorkerFreeRtos::begin() {
  if (!go_) go_ = xSemaphoreCreateBinary();
  if (!back_) back_ = xSemaphoreCreateBinary();
  return go_ && back_;
}

bool WorkerFreeRtos::start(Fn fn, void* ctx) {
  if (running_ || !begin()) return false;
  fn_ = fn;
  ctx_ = ctx;
  running_ = true;
  // misma prioridad que la App: el turno lo deciden los semáforos, no el planificador
  BaseType_t ok = xTaskCreatePinnedToCore(entry_, "trabajador", stack_, this, uxTaskPriorityGet(nullptr), nullptr,
                                          core_);
  if (ok != pdPASS) { running_ = false; return false; }
  return true;
}

void WorkerFreeRtos::entry_(void* arg) {
  WorkerFreeRtos& w = *static_cast<WorkerFreeRtos*>(arg);
  xSemaphoreTake(w.go_, portMAX_DELAY);    // no corre nada hasta el primer resume()
  w.fn_(w.ctx_);
  w.running_ = false;
  xSemaphoreGive(w.back_);                 // devuelve el turno por última vez
  vTaskDelete(nullptr);
}

void WorkerFreeRtos::resume() {
  if (!running_) return;
  xSemaphoreGive(go_);
  xSemaphoreTake(back_, portMAX_DELAY);
}

void WorkerFreeRtos::yield() {
  xSemaphoreGive(back_);
  xSemaphoreTake(go_, portMAX_DELAY);
}

}  // namespace esp32hw
#endif

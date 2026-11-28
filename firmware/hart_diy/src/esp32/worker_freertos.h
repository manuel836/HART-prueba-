// worker_freertos.h — hal::Worker en el ESP32 (S6): una tarea de FreeRTOS que corre
// hart::run_current_trim() / run_loop_check() a pasos con la App (src/hal/worker.h).
// Dos semáforos binarios hacen el turno: resume() = give(trabajador) + take(app);
// yield() = give(app) + take(trabajador). Nunca corren a la vez: la App no necesita
// candados. La tarea vive en el mismo core que la App y se borra al terminar la función.
#pragma once
#if defined(ARDUINO_ARCH_ESP32)
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "../hal/worker.h"

namespace esp32hw {

class WorkerFreeRtos : public hal::Worker {
public:
  // core: el de la App; stack en bytes (run_current_trim + los printf de WriteService)
  explicit WorkerFreeRtos(BaseType_t core = 0, uint32_t stack = 6144) : core_(core), stack_(stack) {}
  bool begin();                                 // crea los semáforos (una vez)
  bool start(Fn fn, void* ctx) override;
  bool running() const override { return running_; }
  void resume() override;
  void yield() override;

private:
  static void entry_(void* arg);
  BaseType_t core_;
  uint32_t stack_;
  SemaphoreHandle_t go_ = nullptr, back_ = nullptr;
  volatile bool running_ = false;
  Fn fn_ = nullptr;
  void* ctx_ = nullptr;
};

}  // namespace esp32hw
#endif

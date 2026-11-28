// worker.h — Trabajador "a pasos" (S5b) para las operaciones largas que el núcleo escribe
// como funciones que esperan (hart::run_current_trim, hart::run_loop_check): esas funciones
// se usan TAL CUAL, porque ya salen de corriente fija en todos los caminos.
//
// La App sigue teniendo un solo hilo lógico: el trabajador SOLO avanza dentro de resume(),
// que la App llama desde su tick(). Cuando necesita algo (una transacción HART, esperar,
// una medición) llama a yield() y la App sigue con lo suyo. Nunca corren los dos a la
// vez: no hacen falta candados y en la PC el resultado es determinista (tiempo virtual).
//
//   ESP32 (S6): una tarea de FreeRTOS (pila de 4 KB, core 0) y dos semáforos binarios:
//               resume() = give(trabajador) + take(app); yield() = give(app) + take(trabajador).
//   PC:         tests/thread_worker.h (std::thread + condition_variable).
//
// El dueño debe dejar que la función termine (resume() hasta que running() sea false)
// antes de destruir el trabajador: WriteService lo hace al cancelar.
#pragma once

namespace hal {

struct Worker {
  typedef void (*Fn)(void* ctx);
  virtual ~Worker() {}
  // Deja lista fn(ctx); no corre nada hasta el primer resume(). false si hay una sin terminar.
  virtual bool start(Fn fn, void* ctx) = 0;
  // true desde start() hasta que fn regresa
  virtual bool running() const = 0;
  // (App) deja correr al trabajador hasta su siguiente yield() o hasta que fn regresa
  virtual void resume() = 0;
  // (trabajador) le devuelve el control a la App
  virtual void yield() = 0;
};

}  // namespace hal

// demo.cpp — La placa virtual en el navegador (S7, Emscripten -> WebAssembly).
//
// Es la MISMA placa virtual (sim/placa.h) con la MISMA app::App que corre el ESP32; la
// página (web/index.html, sin cambios) cree que habla con el ESP32: demo.js cambia fetch()
// por demo_api(), que llama a app::Api::handle() igual que el servidor web.
//
// Sin hilos: GitHub Pages no puede mandar las cabeceras (COOP/COEP) que piden los hilos de
// WebAssembly. La prueba de lazo y el ajuste 4-20 mA (hal::Worker) corren en una FIBRA de
// Emscripten (ASYNCIFY): resume()/yield() cambian de pila como los semáforos del ESP32.
#include <emscripten/emscripten.h>
#include <emscripten/fiber.h>
#include <filesystem>
#include <memory>
#include <string>
#include "../placa.h"

namespace sim {
namespace {

class FiberWorker : public hal::Worker {
public:
  bool start(Fn fn, void* ctx) override {
    if (running_) return false;
    fn_ = fn;
    ctx_ = ctx;
    running_ = true;
    emscripten_fiber_init(&fiber_, entry_, this, c_stack_, sizeof c_stack_, fiber_async_, sizeof fiber_async_);
    return true;
  }
  bool running() const override { return running_; }
  void resume() override {
    if (!running_) return;
    emscripten_fiber_init_from_current_context(&main_, main_async_, sizeof main_async_);
    emscripten_fiber_swap(&main_, &fiber_);
  }
  void yield() override { emscripten_fiber_swap(&fiber_, &main_); }

private:
  static void entry_(void* arg) {
    FiberWorker& w = *static_cast<FiberWorker*>(arg);
    w.fn_(w.ctx_);
    w.running_ = false;
    emscripten_fiber_swap(&w.fiber_, &w.main_);   // una fibra no regresa: devuelve el turno
  }
  emscripten_fiber_t main_{}, fiber_{};
  alignas(16) char c_stack_[64 * 1024];
  alignas(16) char fiber_async_[32 * 1024];
  alignas(16) char main_async_[32 * 1024];
  bool running_ = false;
  Fn fn_ = nullptr;
  void* ctx_ = nullptr;
};

std::unique_ptr<Placa> g_placa;
RespuestaWeb g_resp;
std::string g_texto;

}  // namespace

hal::Worker* nuevo_trabajador() { return new FiberWorker(); }

}  // namespace sim

using sim::g_placa;

extern "C" {

// Los escenarios de sim/escenarios/ (van dentro del .wasm, en /escenarios): JSON con nombre,
// descripción y si el canal HART es analógico (más pesado en un teléfono)
EMSCRIPTEN_KEEPALIVE const char* demo_escenarios() {
  std::string& o = sim::g_texto;
  o = "[";
  std::vector<std::string> nombres;
  for (const auto& e : std::filesystem::directory_iterator("/escenarios"))
    if (e.path().extension() == ".json") nombres.push_back(e.path().stem().string());
  std::sort(nombres.begin(), nombres.end());
  bool primero = true;
  for (const auto& n : nombres) {
    sim::JsonPlano j;
    std::string err;
    if (!j.cargar("/escenarios/" + n + ".json", err)) continue;
    bool analogico = false;   // "analogico": {...} queda aplanado como "analogico.xxx"
    for (const auto& kv : j.valores())
      if (kv.first.rfind("analogico", 0) == 0) { analogico = true; break; }
    if (!primero) o += ",";
    primero = false;
    o += "{\"nombre\":\"" + sim::json_escapar(n) + "\",\"descripcion\":\"" +
         sim::json_escapar(j.texto("descripcion", "")) + "\",\"analogico\":" + (analogico ? "true" : "false") + "}";
  }
  o += "]";
  return o.c_str();
}

// Arranca la placa con un escenario. 1 = bien; 0 = no existe (queda sin_nada)
EMSCRIPTEN_KEEPALIVE int demo_iniciar(const char* escenario) {
  g_placa.reset(new sim::Placa("/escenarios", ""));   // ajustes solo en memoria
  g_placa->con.eco = false;
  std::string err;
  if (g_placa->cargar_escenario(escenario ? escenario : "banco_hart7", err)) return 1;
  g_placa->cargar_escenario("sin_nada", err);
  return 0;
}

// Avanza el reloj virtual (la página lo llama con el tiempo real que pasó)
EMSCRIPTEN_KEEPALIVE void demo_avanzar(int ms) {
  if (g_placa && ms > 0) g_placa->avanzar((uint32_t)ms);
}

// Una petición a la API web: la misma app::Api::handle() que el ESP32. Devuelve el código
// HTTP; el resto se lee con demo_api_tipo/archivo/cuerpo/largo.
EMSCRIPTEN_KEEPALIVE int demo_api(const char* metodo, const char* objetivo, const char* cuerpo) {
  if (!g_placa) return 503;
  sim::g_resp = g_placa->api(metodo ? metodo : "GET", objetivo ? objetivo : "/", cuerpo ? cuerpo : "");
  return sim::g_resp.status;
}
EMSCRIPTEN_KEEPALIVE const char* demo_api_tipo() { return sim::g_resp.tipo.c_str(); }
EMSCRIPTEN_KEEPALIVE const char* demo_api_archivo() { return sim::g_resp.archivo.c_str(); }
EMSCRIPTEN_KEEPALIVE const char* demo_api_cuerpo() { return sim::g_resp.cuerpo.c_str(); }
EMSCRIPTEN_KEEPALIVE int demo_api_largo() { return (int)sim::g_resp.cuerpo.size(); }

// Un comando de la consola (los de la placa y 'sim ...'); devuelve lo que escribió
EMSCRIPTEN_KEEPALIVE const char* demo_cli(const char* linea) {
  if (!g_placa) return "";
  g_placa->con.captura.clear();
  g_placa->ejecutar(linea ? linea : "");
  sim::g_texto = g_placa->con.captura;
  g_placa->con.captura.clear();
  if (g_placa->con.historial.size() > 256u * 1024u) g_placa->con.historial.erase(0, g_placa->con.historial.size() - 128u * 1024u);
  return sim::g_texto.c_str();
}

}  // extern "C"

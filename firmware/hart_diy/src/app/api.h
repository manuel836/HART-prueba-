// api.h — API web portable (S3): la MISMA en el ESP32 (WebServer, S6) y en la placa virtual
// (placa_virtual --web, cpp-httplib). handle() recibe método, ruta, consulta y cuerpo, y
// arma la respuesta en un búfer fijo (o apunta a la página, que vive en flash).
//
//   GET  /                         la página (web/index.html -> ui_page.h)
//   GET  /api/state                todo lo que la pantalla principal necesita (cada ~0.5 s)
//   GET  /api/meas                 mA y V del ADS1115, modo del lazo y último aviso
//   POST /api/power  {"on":bool}   ALIMENTAR / LAZO con los enclavamientos de LoopPower
//                                  (409 si se negó; el porqué, tal cual loop_event_text())
//   POST /api/scan   {"max":N}     busca equipos en 0..N (202; 409 si no se puede)
//   GET  /api/scan                 avance del barrido y equipos encontrados
//   GET  /api/device?addr=N        todo lo leído del equipo; si falta, lanza la lectura (info)
//   GET  /api/pv?addr=N            lectura EN VIVO: la empieza o la renueva y da lo último
//   POST /api/sniff  {"on":bool}   modo escucha (la placa no transmite)
//   GET  /api/sniff?since=S        tramas oídas en el lazo, descritas
//   GET  /api/log?since=S          los mismos mensajes que la CLI (40 por respuesta; "mas")
//   GET  /api/log?fmt=txt          la bitácora como archivo de texto (descarga)
//   GET  /api/stats                estadísticas del maestro y de la lectura en vivo
//   POST /api/stop                 cancela la operación HART en curso
//   GET  /api/export?fmt=json|csv[&addr=N]   inventario (descarga)
//   GET  /api/settings             ajustes (nunca la clave del WiFi) y sus rangos       (S4)
//   POST /api/settings {...}       cambia uno o varios: todo o nada; 400 con el porqué  (S4)
//   POST /api/settings/fabrica     valores de fábrica (la calibración no cambia)        (S4)
//   GET  /api/cal                  calibración de 2 puntos: paso, valores y último aviso (S4)
//   POST /api/cal {"accion":"iniciar","tipo":"ma"|"v","ref1":4,"ref2":20}
//                 {"accion":"siguiente"|"cancelar"|"borrar"}                          (S4)
//   GET  /api/level / POST /api/level {"s":2}   nivel de la señal en mVpp           (S4)
//   POST /api/write/prepare {"dir":0,"campo":"tag","valor":"PT-102","bypass":false}  (S5)
//                                  candados + WriteSession::prepare(): token y antes -> después
//                                  (409 con guard_text() tal cual si un candado no pasa)
//   POST /api/write/commit {"token":N}  WriteSession::commit() con el contexto de AHORA (202)
//   POST /api/write/cancel         descarta la escritura preparada
//   GET  /api/write                estado: pendiente (antes/después, segundos que quedan) y el
//                                  último resultado (rc, eco, releído)
//
// ESCRITURA (S5): la ÚNICA ruta es /api/write/*, que llama a WriteService (prepare -> token
// -> commit), es decir, a hart::check_write() y hart::WriteSession. Las lecturas HART que
// lanza un GET son de la lista blanca (hart::is_read_command()): no cambian nada en el equipo.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "app.h"
#include "json_out.h"
#include "line_log.h"

namespace app {

struct HttpRequest {
  const char* method = "GET";      // "GET" o "POST"
  const char* path = "/";
  const char* query = "";          // sin el '?'
  const char* body = "";
};

struct HttpResponse {
  int status = 200;
  const char* content_type = "application/json; charset=utf-8";
  const char* filename = nullptr;  // != nullptr: Content-Disposition: attachment; filename=...
  const char* allow = nullptr;     // en 405: métodos permitidos
  const char* data = nullptr;      // el cuerpo (el búfer de la Api o la página en flash)
  size_t len = 0;
};

class Api {
public:
  // buf: búfer de respuesta (en el ESP32, estático; 24 KB alcanzan para 16 equipos)
  Api(App& app, char* buf, size_t cap) : app_(app), buf_(buf), cap_(cap) {}
  void set_logs(LineLog* messages, LineLog* frames) { messages_ = messages; frames_ = frames; }
  void handle(const HttpRequest& req, HttpResponse& resp);

  static const char* page();
  static size_t page_len();

private:
  enum class Fmt : uint8_t { JSON, CSV };

  // Rutas
  void state_(JsonOut& j);
  void meas_(JsonOut& j);
  void loop_obj_(JsonOut& j);
  void hart_obj_(JsonOut& j);
  void devices_arr_(JsonOut& j);
  void power_(const HttpRequest& q, HttpResponse& r);
  void scan_post_(const HttpRequest& q, HttpResponse& r);
  void device_(const HttpRequest& q, HttpResponse& r);
  void pv_(const HttpRequest& q, HttpResponse& r);
  void sniff_post_(const HttpRequest& q, HttpResponse& r);
  void log_get_(const HttpRequest& q, HttpResponse& r, LineLog* log, const char* name);
  void stats_(HttpResponse& r);
  void stop_(HttpResponse& r);
  void export_(const HttpRequest& q, HttpResponse& r);
  void log_txt_(HttpResponse& r);
  void settings_obj_(JsonOut& j);
  void settings_post_(const HttpRequest& q, HttpResponse& r);
  void cal_obj_(JsonOut& j);
  void cal_post_(const HttpRequest& q, HttpResponse& r);
  void level_obj_(JsonOut& j);
  void level_post_(const HttpRequest& q, HttpResponse& r);
  void write_obj_(JsonOut& j);
  void write_prepare_(const HttpRequest& q, HttpResponse& r);
  void write_commit_(const HttpRequest& q, HttpResponse& r);

  // Ayudas
  bool addr_arg_(const HttpRequest& q, HttpResponse& r, uint8_t& poll);
  const DeviceInfo* device_or_404_(uint8_t poll, HttpResponse& r);
  void device_obj_(JsonOut& j, const DeviceInfo& d);
  void inventory_obj_(JsonOut& j, const DeviceInfo& d);
  size_t inventory_csv_(char* out, size_t cap, const DeviceCache& c, int only_poll);
  bool hart_can_start_(char* why, size_t n) const;
  void finish_json_(JsonOut& j, HttpResponse& r, int status = 200);
  void error_(HttpResponse& r, int status, const char* fmt, ...) __attribute__((format(printf, 4, 5)));

  App& app_;
  char* buf_;
  size_t cap_;
  LineLog* messages_ = nullptr;
  LineLog* frames_ = nullptr;
  uint32_t info_try_t_[64] = {};   // última lectura de info lanzada por /api/device (por dirección)
  bool info_tried_[64] = {};
};

// Textos para la web
const char* loop_event_code(hart::LoopEvent e);    // "POWER_ON", "LIVE_LOOP_DETECTED", ...
const char* loop_event_level(hart::LoopEvent e);   // "ok", "info", "aviso" o "error"

}  // namespace app

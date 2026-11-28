// web_esp32.h — La página y la API en el ESP32 (S6): WiFi en modo punto de acceso y el
// WebServer de Arduino. Toda petición va a app::Api::handle(), la MISMA que sirve la placa
// virtual con cpp-httplib: aquí solo se traducen método, ruta, consulta y cuerpo.
// Corre en la tarea de la App (core 0): las peticiones nunca se cruzan con App::tick().
#pragma once
#if defined(ARDUINO_ARCH_ESP32)
#include <WebServer.h>
#include "../app/api.h"
#include "../hal/console.h"

namespace esp32hw {

class WebEsp32 {
public:
  explicit WebEsp32(app::Api& api) : api_(api), server_(80) {}
  // Punto de acceso WPA2 con el nombre y la clave de los ajustes (NVS)
  bool begin(const char* ssid, const char* pass, bool factory_pass, hal::Console& con);
  void handle() { if (started_) server_.handleClient(); }
  uint32_t requests() const { return requests_; }
  int clients() const;

private:
  void on_request_();
  app::Api& api_;
  WebServer server_;
  bool started_ = false;
  uint32_t requests_ = 0;
};

}  // namespace esp32hw
#endif

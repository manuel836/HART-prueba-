// web_esp32.cpp — ver web_esp32.h
#if defined(ARDUINO_ARCH_ESP32)
#include "web_esp32.h"
#include <WiFi.h>

namespace esp32hw {

bool WebEsp32::begin(const char* ssid, const char* pass, bool factory_pass, hal::Console& con) {
  WiFi.mode(WIFI_AP);
  if (!WiFi.softAP(ssid, pass)) {
    con.printf("[web] ERROR: no arranco el WiFi '%s' (revisa 'set wifi_ssid' / 'set wifi_clave')\n", ssid);
    return false;
  }
  server_.onNotFound([this]() { on_request_(); });   // todas las rutas: las decide app::Api
  server_.begin();
  started_ = true;
  con.printf("[web] WiFi '%s' (WPA2): conecta el telefono y abre http://%s\n", ssid,
             WiFi.softAPIP().toString().c_str());
  if (factory_pass) con.write("[web] ATENCION: la clave del WiFi es la de fabrica: cambiala con 'set wifi_clave'\n");
  return true;
}

int WebEsp32::clients() const { return started_ ? WiFi.softAPgetStationNum() : 0; }

void WebEsp32::on_request_() {
  requests_++;
  const char* m = "GET";
  switch (server_.method()) {
    case HTTP_GET: m = "GET"; break;
    case HTTP_POST: m = "POST"; break;
    case HTTP_HEAD: m = "HEAD"; break;
    case HTTP_PUT: m = "PUT"; break;
    case HTTP_DELETE: m = "DELETE"; break;
    case HTTP_PATCH: m = "PATCH"; break;
    case HTTP_OPTIONS: m = "OPTIONS"; break;
    default: m = "OTRO"; break;
  }
  String path = server_.uri();
  // La consulta, armada de nuevo con los argumentos (el cuerpo llega aparte como "plain":
  // la página manda JSON y navigator.sendBeacon texto plano)
  String query;
  for (int i = 0; i < server_.args(); i++) {
    String n = server_.argName(i);
    if (n == "plain") continue;
    if (query.length()) query += '&';
    query += n;
    query += '=';
    query += server_.arg(i);
  }
  String body = server_.hasArg("plain") ? server_.arg("plain") : String();
  app::HttpRequest rq;
  rq.method = m;
  rq.path = path.c_str();
  rq.query = query.c_str();
  rq.body = body.c_str();
  app::HttpResponse rs;
  api_.handle(rq, rs);
  if (rs.filename) server_.sendHeader("Content-Disposition", String("attachment; filename=\"") + rs.filename + "\"");
  if (rs.allow) server_.sendHeader("Allow", rs.allow);
  server_.sendHeader("Cache-Control", "no-store");
  // La página vive en flash y la API en el búfer fijo de app::Api: se mandan sin copiarlas
  server_.send_P(rs.status, rs.content_type, rs.data ? rs.data : "", rs.data ? rs.len : 0);
}

}  // namespace esp32hw
#endif

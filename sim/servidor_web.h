// servidor_web.h — Servidor HTTP de la placa virtual (placa_virtual --web PUERTO).
//
// Envuelve cpp-httplib (sim/third_party/cpp-httplib, una sola cabecera, licencia MIT) en
// su propia unidad de compilación: placa_virtual.cpp no la incluye y compila rápido. Cada
// petición se pasa a 'manejar', que corre la MISMA app::Api del ESP32 bajo el candado de
// la placa virtual (el reloj virtual y las peticiones nunca corren a la vez).
#pragma once
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace sim {

struct PeticionWeb {
  std::string metodo, ruta, consulta, cuerpo;
};

struct RespuestaWeb {
  int status = 200;
  std::string tipo = "application/json; charset=utf-8";
  std::string archivo;     // != "": Content-Disposition: attachment
  std::string permitir;    // cabecera Allow (en 405)
  std::string cuerpo;
};

class ServidorWeb {
public:
  using Manejador = std::function<void(const PeticionWeb&, RespuestaWeb&)>;
  ServidorWeb();
  ~ServidorWeb();
  // Escucha en host:puerto en un hilo aparte. false (y err) si no se pudo abrir el puerto.
  bool iniciar(const std::string& host, int puerto, Manejador m, std::string& err);
  void detener();

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

// Direcciones IPv4 de la PC en la red local (para abrir la página desde el teléfono).
std::vector<std::string> direcciones_lan();

}  // namespace sim

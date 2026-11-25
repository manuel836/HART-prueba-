// json_mini.h — Lector de JSON mínimo (sin dependencias) para escenarios y ajustes.
//
// Aplana el documento en claves con puntos: {"placa": {"shunt_ohm": 10.06}} queda como
// "placa.shunt_ohm" -> "10.06"; los arreglos como "equipos.0.tag" y "equipos.#" -> "N".
#pragma once
#include <map>
#include <string>

namespace sim {

class JsonPlano {
public:
  bool parse(const std::string& texto, std::string& error);
  bool cargar(const std::string& ruta, std::string& error);

  bool tiene(const std::string& clave) const { return v_.count(clave) != 0; }
  double num(const std::string& clave, double def) const;
  bool booleano(const std::string& clave, bool def) const;
  std::string texto(const std::string& clave, const std::string& def) const;
  const std::map<std::string, std::string>& valores() const { return v_; }

private:
  bool valor_(const std::string& clave);
  bool cadena_(std::string& out);
  void espacios_();
  std::map<std::string, std::string> v_;
  const char* p_ = nullptr;
  const char* fin_ = nullptr;
  std::string err_;
};

// Escapa una cadena para escribirla entre comillas en JSON.
std::string json_escapar(const std::string& s);

}  // namespace sim

// hal_sim.h — Implementaciones de src/hal/ para la placa virtual (PC).
#pragma once
#include <cstdio>
#include <map>
#include <string>
#include "../firmware/hart_diy/src/hal/hal.h"
#include "modelo_placa.h"

namespace sim {

// Reloj virtual: el tiempo solo avanza cuando la placa virtual lo dice.
struct RelojVirtual : hal::Clock {
  uint32_t t = 0;
  uint32_t now_ms() override { return t; }
};

// GPIO19 (relevador), GPIO18 (DIP ESCRITURA) y LED sobre el estado del modelo.
struct PlacaIO : hal::BoardIO {
  explicit PlacaIO(EstadoPlaca& e) : e_(e) {}
  void set_relay(bool on) override { e_.gpio19 = on; }
  bool write_enable_level() override { return !e_.dip_escritura; }   // ON = a GND = nivel bajo
  void set_led(bool on) override { e_.led = on; }
private:
  EstadoPlaca& e_;
};

// Consola: escribe a stdout (si eco) y guarda todo en captura (para los guiones).
struct ConsolaSim : hal::Console {
  bool eco = true;
  std::string captura;       // salida desde el último comando (guiones)
  std::string historial;     // toda la salida reciente (para 'sim captura')
  void write(const char* s) override {
    captura += s;
    historial += s;
    if (historial.size() > 8u * 1024u * 1024u) historial.erase(0, historial.size() - 4u * 1024u * 1024u);
    if (eco) { std::fputs(s, stdout); std::fflush(stdout); }
  }
  int read_char() override { return -1; }   // las líneas las entrega la placa virtual
};

// Ajustes en un archivo JSON plano (o solo en memoria si no hay ruta).
class KvArchivo : public hal::KvStore {
public:
  explicit KvArchivo(const std::string& ruta = "");
  bool get_float(const char* key, float& v) override;
  bool set_float(const char* key, float v) override;
  bool get_int(const char* key, int32_t& v) override;
  bool set_int(const char* key, int32_t v) override;
  bool get_str(const char* key, char* out, size_t n) override;
  bool set_str(const char* key, const char* v) override;
  bool erase(const char* key) override;
  bool commit() override;
  const std::string& ruta() const { return ruta_; }
  std::string error;   // último error al cargar

private:
  struct Valor { std::string txt; bool es_texto = false; };
  std::map<std::string, Valor> m_;
  std::string ruta_;
};

}  // namespace sim

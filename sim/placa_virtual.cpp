// placa_virtual.cpp — La placa HART DIY v2 simulada en la PC (docs/simulacion.md §3).
//
// Corre la MISMA app::App que correrá el ESP32, sobre el modelo eléctrico del lazo, un
// ADS1115 con errores, interruptores, puentes y un reloj virtual.
//
//   placa_virtual [--escenario <nombre|archivo.json>] [--kv <ajustes.json>]
//                                                    CLI interactiva (tiempo real)
//   placa_virtual --script <guion.txt> [-v]          corre un guion y verifica la salida
//
// Formato de los guiones (sim/pruebas/*.txt):
//   # comentario            == título de sección
//   > comando               ejecuta un comando (de la placa o "sim ...")
//   ? regex                 alguna línea de la salida del último '>' debe coincidir
//   ! regex                 ninguna línea debe coincidir
//   ?num regex min max      el primer grupo capturado debe quedar en [min, max]
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <iostream>
#include <memory>
#include <mutex>
#include <regex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#include "../firmware/hart_diy/src/app/app.h"
#include "../firmware/hart_diy/src/app/cli.h"
#include "hal_sim.h"
#include "json_mini.h"
#include "modelo_placa.h"

namespace sim {

static bool on_off(const char* s, bool& out) {
  if (app::str_eq(s, "on") || app::str_eq(s, "si") || app::str_eq(s, "puesto")) { out = true; return true; }
  if (app::str_eq(s, "off") || app::str_eq(s, "no") || app::str_eq(s, "quitado")) { out = false; return true; }
  return false;
}

class Placa {
public:
  Placa(const std::string& dir_escenarios, const std::string& kv_ruta)
      : dir_(dir_escenarios), ads_(e_, reloj_), io_(e_), kv_(kv_ruta) {}

  ConsolaSim con;

  bool cargar_escenario(const std::string& nombre, std::string& err) {
    std::string ruta = resolver_ruta_(nombre);
    JsonPlano j;
    if (!j.cargar(ruta, err)) return false;
    EstadoPlaca e;
    std::string c = j.texto("carga", "nada");
    if (c == "nada") e.carga = Carga::NADA;
    else if (c == "tx2") e.carga = Carga::TX2;
    else if (c == "tx4") e.carga = Carga::TX4;
    else if (c == "lazo_vivo") e.carga = Carga::LAZO_VIVO;
    else { err = ruta + ": carga desconocida '" + c + "' (nada|tx2|tx4|lazo_vivo)"; return false; }
    e.tx_ma = j.num("tx_ma", e.tx_ma);
    e.tx_vmin = j.num("tx_vmin", e.tx_vmin);
    e.tx4_vmax = j.num("tx4_vmax", e.tx4_vmax);
    e.dcs_v = j.num("dcs_v", e.dcs_v);
    e.dcs_ohm = j.num("dcs_ohm", e.dcs_ohm);
    e.usb = j.booleano("usb", e.usb);
    e.jp1 = j.booleano("jp1", e.jp1);
    e.jp2 = j.booleano("jp2", e.jp2);
    e.dip_armar = j.booleano("dip_armar", e.dip_armar);
    e.dip_escritura = j.booleano("dip_escritura", e.dip_escritura);
    e.fuente_ext_v = j.num("fuente_ext_v", e.fuente_ext_v);
    e.err.shunt_ohm = j.num("placa.shunt_ohm", e.err.shunt_ohm);
    e.err.divisor = j.num("placa.divisor", e.err.divisor);
    e.err.ads_gan_ma = j.num("placa.ads_gan_ma", e.err.ads_gan_ma);
    e.err.ads_off_ma = j.num("placa.ads_off_ma", e.err.ads_off_ma);
    e.err.ads_gan_v = j.num("placa.ads_gan_v", e.err.ads_gan_v);
    e.err.ads_off_v = j.num("placa.ads_off_v", e.err.ads_off_v);
    e.err.ads_ruido = j.num("placa.ads_ruido", e.err.ads_ruido);
    e_ = e;
    ads_.sembrar((uint32_t)j.num("semilla", 12345));
    escenario_ = j.texto("nombre", nombre);
    con.printf("[sim] escenario %s: %s\n", escenario_.c_str(), j.texto("descripcion", "").c_str());
    reiniciar();
    avanzar(500);   // arranque: el promedio de la medición se llena
    return true;
  }

  // Reinicio del ESP32 (los ajustes en KvStore sobreviven; lo conectado no cambia)
  void reiniciar() {
    e_.gpio19 = false;
    app_.reset(new app::App(io_, ads_, reloj_, kv_, con));
    app_->begin();
    app_->cli().add("sim", "sim ...", "comandos de la placa virtual (sim help)", cmd_sim_, this);
  }

  void avanzar(uint32_t ms) {
    for (uint32_t k = 0; k < ms; k++) {
      reloj_.t++;
      app_->tick();
    }
  }

  void ejecutar(const std::string& linea) {
    app_->cli().exec(linea.c_str());
    // Cambios que destruyen la App: se aplican cuando la CLI ya terminó
    if (!pendiente_escenario_.empty()) {
      std::string n;
      n.swap(pendiente_escenario_);
      std::string err;
      if (!cargar_escenario(n, err)) con.printf("[sim] %s\n", err.c_str());
    }
    if (pendiente_reinicio_) {
      pendiente_reinicio_ = false;
      con.write("[sim] reinicio del ESP32\n");
      reiniciar();
      avanzar(500);
    }
  }

  double factor() const { return factor_; }

private:
  std::string resolver_ruta_(const std::string& nombre) const {
    if (nombre.find(".json") != std::string::npos) return nombre;
    return dir_ + "/" + nombre + ".json";
  }

  static void cmd_sim_(void* ctx, int argc, char** argv) { static_cast<Placa*>(ctx)->sim_(argc, argv); }

  void estado_() {
    Nodos n = resolver(e_);
    con.printf("K1=%s  LED1=%s  GPIO19=%d  VSUP=%.2f V  JP1=%s  JP2=%s  ARMAR=%s  ESCRITURA=%s  USB=%s  fuente_ext=",
               n.k1 ? "cerrado" : "abierto", n.k1 ? "encendido" : "apagado", e_.gpio19 ? 1 : 0, n.vsup,
               e_.jp1 ? "puesto" : "quitado", e_.jp2 ? "puesto" : "quitado", e_.dip_armar ? "ON" : "OFF",
               e_.dip_escritura ? "ON" : "OFF", e_.usb ? "si" : "no");
    if (e_.fuente_ext_v > 0) con.printf("%.1f V\n", e_.fuente_ext_v); else con.write("off\n");
    con.printf("carga=%s", nombre_carga(e_.carga));
    if (e_.carga == Carga::TX2) con.printf(" (%.3f mA, arranque %.1f V)", e_.tx_ma, e_.tx_vmin);
    if (e_.carga == Carga::TX4) con.printf(" (%.3f mA, max %.1f V)", e_.tx_ma, e_.tx4_vmax);
    if (e_.carga == Carga::LAZO_VIVO) con.printf(" (DCS %.1f V + %.0f ohm, transmisor %.3f mA)", e_.dcs_v, e_.dcs_ohm, e_.tx_ma);
    con.printf("  falla=%s", nombre_falla(e_.falla));
    if (e_.falla == Falla::EXTERNO) con.printf(" (%.1f V)", e_.falla_v);
    con.printf("  t=%.3f s  escenario=%s\n", reloj_.t / 1000.0, escenario_.c_str());
  }

  void ayuda_() {
    con.write(
        "Comandos de la placa virtual:\n"
        "  sim escenario <nombre>          carga sim/escenarios/<nombre>.json (reinicia el ESP32)\n"
        "  sim reiniciar                   reinicia el ESP32 (los ajustes guardados se conservan)\n"
        "  sim estado                      K1, LED1, VSUP, puentes, interruptores, carga, falla\n"
        "  sim medir                       multimetro patron: I en serie y V en bornes (valores reales)\n"
        "  sim dip escritura|armar on|off  interruptor SW1\n"
        "  sim jp1|jp2 on|off              puentes BOOST y 4 HILOS\n"
        "  sim fuente <V>|off              FUENTE EXT en J3\n"
        "  sim falla corto|abierto|externo <V>|ads|alreves|ninguna\n"
        "  sim tx <mA>                     corriente del transmisor (o de la salida de 4 hilos)\n"
        "  sim tiempo paso <ms>            avanza el reloj virtual\n"
        "  sim tiempo x1|x10|x<n>          velocidad del reloj en modo interactivo\n");
  }

  void sim_(int argc, char** argv) {
    if (argc < 2 || app::str_eq(argv[1], "help")) { ayuda_(); return; }
    const char* c = argv[1];
    bool b = false;
    float f = 0;
    if (app::str_eq(c, "escenario") && argc >= 3) { pendiente_escenario_ = argv[2]; return; }
    if (app::str_eq(c, "reiniciar")) { pendiente_reinicio_ = true; return; }
    if (app::str_eq(c, "estado")) { estado_(); return; }
    if (app::str_eq(c, "medir")) {
      Nodos n = resolver(e_);
      con.printf("patron: I=%.3f mA (multimetro en serie)  V=%.3f V (en bornes)  I_shunt=%.3f mA\n",
                 n.i_carga_ma, n.v_bornes(), n.i_shunt_ma);
      return;
    }
    if (app::str_eq(c, "dip") && argc >= 4 && on_off(argv[3], b)) {
      if (app::str_eq(argv[2], "escritura")) { e_.dip_escritura = b; con.printf("[sim] DIP ESCRITURA en %s\n", b ? "ON" : "OFF"); return; }
      if (app::str_eq(argv[2], "armar")) { e_.dip_armar = b; con.printf("[sim] DIP ARMAR 24V en %s\n", b ? "ON" : "OFF"); return; }
    }
    if ((app::str_eq(c, "jp1") || app::str_eq(c, "jp2")) && argc >= 3 && on_off(argv[2], b)) {
      (app::str_eq(c, "jp1") ? e_.jp1 : e_.jp2) = b;
      con.printf("[sim] %s %s\n", app::str_eq(c, "jp1") ? "JP1 (BOOST)" : "JP2 (4 HILOS)", b ? "puesto" : "quitado");
      return;
    }
    if (app::str_eq(c, "fuente") && argc >= 3) {
      if (on_off(argv[2], b) && !b) { e_.fuente_ext_v = 0; con.write("[sim] FUENTE EXT desconectada\n"); return; }
      if (app::parse_float(argv[2], f) && f >= 0 && f <= 40) {
        e_.fuente_ext_v = f;
        con.printf("[sim] FUENTE EXT de %.1f V en J3\n", f);
        return;
      }
    }
    if (app::str_eq(c, "falla") && argc >= 3) {
      const char* t = argv[2];
      Falla nf;
      if (app::str_eq(t, "ninguna")) nf = Falla::NINGUNA;
      else if (app::str_eq(t, "corto")) nf = Falla::CORTO;
      else if (app::str_eq(t, "abierto")) nf = Falla::ABIERTO;
      else if (app::str_eq(t, "ads")) nf = Falla::ADS;
      else if (app::str_eq(t, "alreves")) nf = Falla::ALREVES;
      else if (app::str_eq(t, "externo")) {
        nf = Falla::EXTERNO;
        e_.falla_v = (argc >= 4 && app::parse_float(argv[3], f)) ? f : 24.0;
      } else { con.write("uso: sim falla corto|abierto|externo <V>|ads|alreves|ninguna\n"); return; }
      e_.falla = nf;
      con.printf("[sim] falla: %s\n", nombre_falla(nf));
      return;
    }
    if (app::str_eq(c, "tx") && argc >= 3 && app::parse_float(argv[2], f) && f >= 0 && f <= 40) {
      e_.tx_ma = f;
      con.printf("[sim] transmisor a %.3f mA\n", f);
      return;
    }
    if (app::str_eq(c, "tiempo") && argc >= 3) {
      if (app::str_eq(argv[2], "paso") && argc >= 4 && app::parse_float(argv[3], f) && f >= 0 && f <= 86400000.0f) {
        avanzar((uint32_t)f);
        return;
      }
      if ((argv[2][0] == 'x' || argv[2][0] == 'X') && app::parse_float(argv[2] + 1, f) && f > 0 && f <= 1000) {
        factor_ = f;
        con.printf("[sim] reloj a x%g\n", f);
        return;
      }
    }
    if (app::str_eq(c, "pv") || app::str_eq(c, "ruido")) { con.write("[sim] disponible a partir de S2 (canal HART)\n"); return; }
    con.write("comando de simulacion no reconocido (escribe 'sim help')\n");
  }

  std::string dir_;
  EstadoPlaca e_;
  RelojVirtual reloj_;
  AdsVirtual ads_;
  PlacaIO io_;
  KvArchivo kv_;
  std::unique_ptr<app::App> app_;
  std::string pendiente_escenario_, escenario_;
  bool pendiente_reinicio_ = false;
  double factor_ = 1.0;
};

// --------------------------------------------------------------- guiones
static std::string recortar(const std::string& s) {
  size_t a = s.find_first_not_of(" \t\r\n");
  if (a == std::string::npos) return "";
  size_t b = s.find_last_not_of(" \t\r\n");
  return s.substr(a, b - a + 1);
}

static std::vector<std::string> lineas_de(const std::string& s) {
  std::vector<std::string> v;
  std::stringstream ss(s);
  std::string l;
  while (std::getline(ss, l)) v.push_back(l);
  return v;
}

static int correr_guion(Placa& p, const std::string& ruta, bool verbose) {
  std::ifstream f(ruta);
  if (!f) { std::fprintf(stderr, "no se pudo abrir el guion %s\n", ruta.c_str()); return 2; }
  p.con.eco = verbose;
  std::string nombre = ruta.substr(ruta.find_last_of("/\\") + 1);
  std::printf("== Guion %s\n", ruta.c_str());
  int ok = 0, mal = 0, nlinea = 0;
  std::string salida, linea;
  auto mostrar_salida = [&]() {
    std::printf("         salida del ultimo comando:\n");
    for (const auto& l : lineas_de(salida)) std::printf("         | %s\n", l.c_str());
  };
  while (std::getline(f, linea)) {
    nlinea++;
    std::string t = recortar(linea);
    if (t.empty() || t[0] == '#') continue;
    if (t.rfind("==", 0) == 0) { std::printf("-- %s\n", recortar(t.substr(2)).c_str()); continue; }
    if (t[0] == '>') {
      std::string cmd = recortar(t.substr(1));
      std::printf("   > %s\n", cmd.c_str());
      p.con.captura.clear();
      p.ejecutar(cmd);
      salida = p.con.captura;
      continue;
    }
    bool es_num = t.rfind("?num", 0) == 0;
    if (!es_num && t[0] != '?' && t[0] != '!') {
      std::printf("   FALLA linea %d: no se entiende '%s'\n", nlinea, t.c_str());
      mal++;
      continue;
    }
    std::string resto = recortar(t.substr(es_num ? 4 : 1));
    double lo = 0, hi = 0;
    if (es_num) {
      size_t s2 = resto.find_last_of(" \t");
      size_t s1 = s2 == std::string::npos ? std::string::npos : resto.find_last_of(" \t", resto.find_last_not_of(" \t", s2));
      if (s1 == std::string::npos) { std::printf("   FALLA linea %d: ?num necesita regex min max\n", nlinea); mal++; continue; }
      lo = std::atof(resto.substr(s1 + 1, s2 - s1 - 1).c_str());
      hi = std::atof(resto.substr(s2 + 1).c_str());
      resto = recortar(resto.substr(0, s1));
    }
    std::regex re;
    try { re = std::regex(resto); }
    catch (const std::regex_error&) { std::printf("   FALLA linea %d: regex invalida '%s'\n", nlinea, resto.c_str()); mal++; continue; }
    bool paso = false;
    std::string detalle;
    std::smatch m;
    if (t[0] == '!') {
      paso = true;
      for (const auto& l : lineas_de(salida)) if (std::regex_search(l, re)) { paso = false; detalle = " (aparecio: " + l + ")"; break; }
    } else {
      for (const auto& l : lineas_de(salida)) {
        if (!std::regex_search(l, m, re)) continue;
        if (!es_num) { paso = true; break; }
        if (m.size() < 2) { detalle = " (la regex no tiene grupo)"; break; }
        double x = std::atof(m[1].str().c_str());
        char b[96];
        std::snprintf(b, sizeof b, " -> %s en [%g, %g]", m[1].str().c_str(), lo, hi);
        detalle = b;
        paso = x >= lo && x <= hi;
        break;
      }
    }
    std::printf("   %s %s%s\n", paso ? "ok   " : "FALLA", t.c_str(), detalle.c_str());
    if (paso) ok++;
    else { mal++; std::printf("         (linea %d)\n", nlinea); mostrar_salida(); }
  }
  std::printf("RESULTADO %s: %d verificaciones OK, %d fallas\n", nombre.c_str(), ok, mal);
  return mal == 0 ? 0 : 1;
}

// ----------------------------------------------------------- interactivo
static int interactivo(Placa& p) {
  std::mutex mx;
  std::deque<std::string> cola;
  std::atomic<bool> fin{false};
  std::thread lector([&]() {
    std::string l;
    while (std::getline(std::cin, l)) { std::lock_guard<std::mutex> g(mx); cola.push_back(l); }
    fin = true;
  });
  std::printf("Placa virtual HART DIY v2. 'help' = comandos de la placa, 'sim help' = simulacion, Ctrl+D (Ctrl+Z en Windows) = salir.\n> ");
  std::fflush(stdout);
  using reloj = std::chrono::steady_clock;
  auto t_prev = reloj::now();
  double resto_ms = 0;
  while (true) {
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    auto ahora = reloj::now();
    resto_ms += std::chrono::duration<double, std::milli>(ahora - t_prev).count() * p.factor();
    t_prev = ahora;
    if (resto_ms >= 1) {
      uint32_t ms = (uint32_t)std::min(resto_ms, 3600000.0);
      p.avanzar(ms);
      resto_ms -= ms;
    }
    std::deque<std::string> l;
    { std::lock_guard<std::mutex> g(mx); l.swap(cola); }
    for (const auto& x : l) {
      std::string t = recortar(x);
      if (t == "salir" || t == "exit") { lector.detach(); return 0; }
      if (!t.empty()) p.ejecutar(t);
      std::printf("> ");
      std::fflush(stdout);
    }
    if (fin && l.empty()) break;
  }
  lector.join();
  std::printf("\n");
  return 0;
}

}  // namespace sim

static std::string dir_del_programa(const char* argv0) {
  std::string s(argv0 ? argv0 : "");
  size_t k = s.find_last_of("/\\");
  return k == std::string::npos ? std::string(".") : s.substr(0, k);
}

int main(int argc, char** argv) {
  std::string escenario = "sin_nada", guion, kv;
  bool verbose = false;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    if ((a == "--escenario" || a == "-e") && i + 1 < argc) escenario = argv[++i];
    else if ((a == "--script" || a == "-s") && i + 1 < argc) guion = argv[++i];
    else if (a == "--kv" && i + 1 < argc) kv = argv[++i];
    else if (a == "-v") verbose = true;
    else {
      std::printf("uso: %s [--escenario <nombre|archivo.json>] [--kv <ajustes.json>] [--script <guion.txt> [-v]]\n", argv[0]);
      return a == "-h" || a == "--help" ? 0 : 2;
    }
  }
  sim::Placa p(dir_del_programa(argv[0]) + "/escenarios", kv);
  p.con.eco = guion.empty() || verbose;
  std::string err;
  if (!guion.empty()) {
    if (!p.cargar_escenario("sin_nada", err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 2; }
    return sim::correr_guion(p, guion, verbose);
  }
  if (!p.cargar_escenario(escenario, err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 2; }
  return sim::interactivo(p);
}

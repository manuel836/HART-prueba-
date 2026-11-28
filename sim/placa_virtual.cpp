// placa_virtual.cpp — La placa HART DIY v2 simulada en la PC (docs/simulacion.md §3).
//
// Corre la MISMA app::App que correrá el ESP32, sobre el modelo eléctrico del lazo, un
// ADS1115 con errores, interruptores, puentes, un reloj virtual y (S2) el canal HART en
// modo bytes con transmisores simulados y un maestro primario (DCS).
//
//   placa_virtual [--escenario <nombre|archivo.json>] [--kv <ajustes.json>]
//                                                    CLI interactiva (tiempo real)
//   placa_virtual --script <guion.txt> [-v]          corre un guion y verifica la salida
//   placa_virtual --escenario banco_hart7 --web 8080 además sirve la página y la API (S3)
//                                                    en http://localhost:8080 y en la red local
//
// Formato de los guiones (sim/pruebas/*.txt):
//   # comentario            == título de sección
//   > comando               ejecuta un comando (de la placa o "sim ...")
//   ? regex                 alguna línea de la salida del último '>' debe coincidir
//   ! regex                 ninguna línea debe coincidir
//   ?num regex min max      el primer grupo capturado debe quedar en [min, max]
//   ?set nombre regex       guarda el primer grupo capturado; ${nombre} lo usa en un '>'
//                           (p. ej. el código que da 'wr' para teclear 'confirmar ${token}')
#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <regex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#include "../firmware/hart_diy/src/app/api.h"
#include "../firmware/hart_diy/src/app/app.h"
#include "../firmware/hart_diy/src/app/cli.h"
#include "../firmware/hart_diy/src/app/line_log.h"
#include "../firmware/hart_diy/src/app/write_service.h"
#include "../tests/thread_worker.h"
#include <filesystem>
#include "canal_hart.h"
#include "phy_analogica.h"
#include "hal_sim.h"
#include "json_mini.h"
#include "modelo_placa.h"
#include "servidor_web.h"

#include "placa.h"

namespace sim {

hal::Worker* nuevo_trabajador() { return new ThreadWorker(); }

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
  std::map<std::string, std::string> vars;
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
      for (const auto& kv : vars) {        // ${nombre} -> lo capturado con ?set
        std::string k = "${" + kv.first + "}";
        for (size_t at = cmd.find(k); at != std::string::npos; at = cmd.find(k)) cmd.replace(at, k.size(), kv.second);
      }
      std::printf("   > %s\n", cmd.c_str());
      p.con.captura.clear();
      p.ejecutar(cmd);
      salida = p.con.captura;
      continue;
    }
    if (t.rfind("?set ", 0) == 0) {
      std::string resto = recortar(t.substr(5));
      size_t sp = resto.find_first_of(" \t");
      std::string nombre = sp == std::string::npos ? "" : resto.substr(0, sp);
      std::string rx = sp == std::string::npos ? "" : recortar(resto.substr(sp));
      bool paso = false;
      try {
        std::regex re(rx);
        std::smatch m;
        for (const auto& l : lineas_de(salida))
          if (std::regex_search(l, m, re) && m.size() >= 2) { vars[nombre] = m[1].str(); paso = true; break; }
      } catch (const std::regex_error&) {}
      std::printf("   %s %s%s\n", paso ? "ok   " : "FALLA", t.c_str(), paso ? (" -> " + vars[nombre]).c_str() : "");
      if (paso) ok++;
      else { mal++; std::printf("         (linea %d)\n", nlinea); mostrar_salida(); }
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
static std::atomic<bool> g_salir{false};
static void al_senal(int) { g_salir = true; }

// placa: candado de la placa (el reloj virtual, la CLI y las peticiones web no corren a la vez).
// web: con el servidor encendido, sigue corriendo aunque se cierre la entrada (hasta Ctrl+C).
static int interactivo(Placa& p, std::mutex& placa, bool web) {
  std::mutex mx;
  std::deque<std::string> cola;
  std::atomic<bool> fin{false};
  std::thread lector([&]() {
    std::string l;
    while (std::getline(std::cin, l)) { std::lock_guard<std::mutex> g(mx); cola.push_back(l); }
    fin = true;
  });
  std::printf("Placa virtual HART DIY v2. 'help' = comandos de la placa, 'sim help' = simulacion, %s.\n> ",
              web ? "Ctrl+C = salir" : "Ctrl+D (Ctrl+Z en Windows) = salir");
  std::fflush(stdout);
  using reloj = std::chrono::steady_clock;
  auto t_prev = reloj::now();
  double resto_ms = 0;
  while (!g_salir) {
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    auto ahora = reloj::now();
    resto_ms += std::chrono::duration<double, std::milli>(ahora - t_prev).count() * p.factor();
    t_prev = ahora;
    if (resto_ms >= 1) {
      uint32_t ms = (uint32_t)std::min(resto_ms, 3600000.0);
      std::lock_guard<std::mutex> g(placa);
      p.avanzar(ms);
      resto_ms -= ms;
    }
    std::deque<std::string> l;
    { std::lock_guard<std::mutex> g(mx); l.swap(cola); }
    for (const auto& x : l) {
      std::string t = recortar(x);
      if (t == "salir" || t == "exit") { lector.detach(); return 0; }
      if (!t.empty()) { std::lock_guard<std::mutex> g(placa); p.ejecutar(t); }
      std::printf("> ");
      std::fflush(stdout);
    }
    if (fin && l.empty() && !web) break;
  }
  if (fin) lector.join(); else lector.detach();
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
  std::string escenario = "sin_nada", guion, kv, host = "0.0.0.0";
  bool verbose = false;
  int puerto = 0;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    if ((a == "--escenario" || a == "-e") && i + 1 < argc) escenario = argv[++i];
    else if ((a == "--script" || a == "-s") && i + 1 < argc) guion = argv[++i];
    else if (a == "--kv" && i + 1 < argc) kv = argv[++i];
    else if (a == "--web" && i + 1 < argc) puerto = std::atoi(argv[++i]);
    else if (a == "--host" && i + 1 < argc) host = argv[++i];
    else if (a == "-v") verbose = true;
    else {
      std::printf("uso: %s [--escenario <nombre|archivo.json>] [--kv <ajustes.json>] [--web <puerto> [--host <ip>]]\n"
                  "       %s --script <guion.txt> [-v]\n", argv[0], argv[0]);
      return a == "-h" || a == "--help" ? 0 : 2;
    }
  }
  if (puerto < 0 || puerto > 65535) { std::fprintf(stderr, "puerto invalido\n"); return 2; }
  sim::Placa p(dir_del_programa(argv[0]) + "/escenarios", kv);
  p.con.eco = guion.empty() || verbose;
  std::string err;
  if (!guion.empty()) {
    if (!p.cargar_escenario("sin_nada", err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 2; }
    return sim::correr_guion(p, guion, verbose);
  }
  if (!p.cargar_escenario(escenario, err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 2; }
  std::mutex placa;
  sim::ServidorWeb web;
  if (puerto > 0) {
    bool ok = web.iniciar(host, puerto, [&](const sim::PeticionWeb& q, sim::RespuestaWeb& r) {
      std::lock_guard<std::mutex> g(placa);
      r = p.api(q);
    }, err);
    if (!ok) { std::fprintf(stderr, "%s\n", err.c_str()); return 2; }
    std::printf("[web] pagina y API en http://localhost:%d\n", puerto);
    for (const auto& ip : sim::direcciones_lan())
      std::printf("[web] desde el telefono (misma red WiFi): http://%s:%d\n", ip.c_str(), puerto);
#ifdef _WIN32
    std::printf("[web] desde el telefono: http://<IP de esta PC>:%d (la IP sale con 'ipconfig'; permite el "
                "acceso en el aviso del Firewall de Windows)\n", puerto);
#endif
    std::fflush(stdout);
  }
  std::signal(SIGINT, sim::al_senal);
  std::signal(SIGTERM, sim::al_senal);
  int rc = sim::interactivo(p, placa, puerto > 0);
  web.detener();
  return rc;
}

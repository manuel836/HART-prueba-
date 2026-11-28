// placa.h — La placa virtual sin la terminal (S7): el "ESP32" (struct Firmware: la MISMA
// app::App que el ESP32) y la placa (class Placa: modelo eléctrico, ADS1115 con errores,
// canal HART, equipos, DCS, comandos 'sim', API). La usan placa_virtual.cpp (CLI, guiones y
// --web en la PC) y wasm/demo.cpp (la demo en el navegador).
//
// El trabajador de la prueba de lazo y del ajuste 4-20 mA lo da cada programa con
// nuevo_trabajador(): un hilo a turnos en la PC (tests/thread_worker.h), una fibra de
// Emscripten en el navegador (sin hilos: GitHub Pages no da las cabeceras que los piden).
#pragma once
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>
#include "../firmware/hart_diy/src/app/api.h"
#include "../firmware/hart_diy/src/app/app.h"
#include "../firmware/hart_diy/src/app/cli.h"
#include "../firmware/hart_diy/src/app/line_log.h"
#include "../firmware/hart_diy/src/app/write_service.h"
#include "../firmware/hart_diy/src/hal/worker.h"
#include "canal_hart.h"
#include "hal_sim.h"
#include "json_mini.h"
#include "modelo_placa.h"
#include "phy_analogica.h"
#include "servidor_web.h"

namespace sim {

// Lo define cada programa (placa_virtual.cpp / wasm/demo.cpp)
hal::Worker* nuevo_trabajador();


inline bool on_off(const char* s, bool& out) {
  if (app::str_eq(s, "on") || app::str_eq(s, "si") || app::str_eq(s, "puesto")) { out = true; return true; }
  if (app::str_eq(s, "off") || app::str_eq(s, "no") || app::str_eq(s, "quitado")) { out = false; return true; }
  return false;
}

// El "ESP32" de la placa virtual: la App, sus piezas HART y la API web. Se recrea en cada
// reinicio. Todo escribe a través de LogConsole: la consola real y la bitácora de la web.
struct Firmware {
  static const size_t API_BUF = 24 * 1024;   // el mismo búfer que tendrá el ESP32
  Firmware(hal::BoardIO& io, hal::MeasIO& ads, hal::Clock& reloj, hal::KvStore& kv, hal::Console& con,
           hal::HartPhy& phy)
      : con_log(con, mensajes, reloj), app(io, ads, reloj, kv, con_log), master(phy), svc(master, cache, con_log),
        modem(master, phy, con_log), writer(app, master, svc, cache, con_log), buf(API_BUF),
        api(app, buf.data(), buf.size()) {
    svc.set_frame_log(&tramas);
    api.set_logs(&mensajes, &tramas);
    writer.attach_worker(*trabajador);
  }
  std::unique_ptr<hal::Worker> trabajador{nuevo_trabajador()};   // antes que writer: WriteService lo deja terminar
  app::MessageLog mensajes;
  app::FrameLog tramas;
  app::LogConsole con_log;
  app::App app;
  app::HartMaster master;
  app::DeviceCache cache;
  app::HartService svc;
  app::ModemTools modem;
  app::WriteService writer;
  std::vector<char> buf;
  app::Api api;
};

inline void copiar(char* dst, size_t n, const std::string& s) {
  std::strncpy(dst, s.c_str(), n - 1);
  dst[n - 1] = '\0';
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
    else if (c == "resistencia") e.carga = Carga::RESISTENCIA;
    else { err = ruta + ": carga desconocida '" + c + "' (nada|tx2|tx4|lazo_vivo|resistencia)"; return false; }
    e.r_ohm = j.num("resistencia_ohm", e.r_ohm);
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

    // Lo HART: el canal, los equipos y el DCS se arman de nuevo con cada escenario
    fw_.reset();
    dcs_.reset();
    equipos_.clear();
    ana_ = nullptr;
    phy_.reset();
    bus_.reset(new BusHart());
    bool analogico = false;
    for (const auto& kv : j.valores()) if (kv.first.rfind("analogico.", 0) == 0) analogico = true;
    if (analogico) {
      ConfigAnalogica ca;
      ca.senal_mvpp = j.num("analogico.senal_mvpp", ca.senal_mvpp);
      ca.amplitud_ma = j.num("analogico.amplitud_ma", ca.amplitud_ma);
      ca.dcs_mvpp = j.num("analogico.dcs_mvpp", ca.dcs_mvpp);
      ca.tono_err = j.num("analogico.tono_err", ca.tono_err);
      ca.hum_vpp = j.num("analogico.hum_vpp", ca.hum_vpp);
      ca.hum_hz = j.num("analogico.hum_hz", ca.hum_hz);
      ca.ruido_vrms = j.num("analogico.ruido_mvrms", 0) / 1000.0;
      ca.adc_ruido = j.num("analogico.adc_ruido", ca.adc_ruido);
      ca.fs_err = j.num("analogico.fs_err", ca.fs_err);
      ca.semilla = (uint64_t)j.num("analogico.semilla", 1);
      ana_ = new PhyAnalogica(*bus_, ca);
      phy_.reset(ana_);
    } else {
      phy_.reset(new PhyBytes(*bus_));
    }
    int ne = (int)j.num("equipos.#", 0);
    for (int i = 0; i < ne; i++) {
      std::string p = "equipos." + std::to_string(i) + ".";
      Device d;
      d.poll = (uint8_t)j.num(p + "poll", 0);
      d.hart_rev = (uint8_t)j.num(p + "hart", 7);
      d.mfr = (uint8_t)j.num(p + "fabricante", d.mfr);
      d.dev_type = (uint8_t)j.num(p + "tipo", d.dev_type);
      d.dev_id = (uint32_t)j.num(p + "id", d.dev_id);
      d.preambles = (uint8_t)j.num(p + "preambulos", d.preambles);
      d.resp_preambles = d.preambles;
      copiar(d.tag, sizeof d.tag, j.texto(p + "tag", d.tag));
      copiar(d.desc, sizeof d.desc, j.texto(p + "descriptor", d.desc));
      copiar(d.msg, sizeof d.msg, j.texto(p + "mensaje", ""));
      copiar(d.long_tag, sizeof d.long_tag, j.texto(p + "tag_largo", d.tag));
      d.pv = (float)j.num(p + "pv", d.pv);
      d.pv_units = (uint8_t)j.num(p + "unidades", d.pv_units);
      d.range_units = d.pv_units;
      d.lrv = (float)j.num(p + "lrv", d.lrv);
      d.urv = (float)j.num(p + "urv", d.urv);
      d.damping = (float)j.num(p + "amortiguamiento", d.damping);
      d.sv = (float)j.num(p + "sv", 25.0);   // temperatura del sensor
      d.sv_units = (uint8_t)j.num(p + "unidades_sv", d.sv_units);
      d.sensor_lo = (float)j.num(p + "sensor_lo", d.sensor_lo);
      d.sensor_hi = (float)j.num(p + "sensor_hi", d.sensor_hi);
      d.sensor_serial = (uint32_t)j.num(p + "serie_sensor", d.sensor_serial);
      d.min_span = (float)j.num(p + "span_minimo", d.min_span);
      d.loop_current_on = j.booleano(p + "corriente_lazo", d.poll == 0);
      d.dac_a = (float)j.num(p + "dac_a", d.dac_a);
      d.dac_b = (float)j.num(p + "dac_b", d.dac_b);
      d.write_protect = j.booleano(p + "protegido", false) ? 1 : 0;
      d.locked = j.booleano(p + "bloqueo", false);
      std::unique_ptr<EquipoBus> eq(new EquipoBus(*bus_, d));
      eq->demora_ms = (uint32_t)j.num(p + "demora_ms", 20);
      eq->burst = j.booleano(p + "burst", false);
      eq->burst_cmd = (uint8_t)j.num(p + "burst_cmd", 3);
      eq->pv_rampa = j.num(p + "pv_rampa", 0);
      eq->pv_ruido = j.num(p + "pv_ruido", 0);
      equipos_.push_back(std::move(eq));
    }
    if (j.tiene("dcs.periodo_ms")) {
      dcs_.reset(new MaestroDcs(*bus_));
      dcs_->periodo_ms = (uint32_t)j.num("dcs.periodo_ms", 1000);
      dcs_->cmd = (uint8_t)j.num("dcs.cmd", 3);
      dcs_->poll = (uint8_t)j.num("dcs.poll", 0);
      if (ana_) ana_->fijar_dcs(dcs_->id());
    }

    e_ = e;
    ads_.sembrar((uint32_t)j.num("semilla", 12345));
    escenario_ = j.texto("nombre", nombre);
    con.printf("[sim] escenario %s%s: %s\n", escenario_.c_str(), ana_ ? " (canal HART ANALOGICO)" : "",
               j.texto("descripcion", "").c_str());
    reiniciar();
    avanzar(500);   // arranque: el promedio de la medición se llena
    return true;
  }

  // Reinicio del ESP32 (los ajustes en KvStore sobreviven; lo conectado no cambia)
  void reiniciar() {
    e_.gpio19 = false;
    fw_.reset();
    if (phy_) phy_->reiniciar();
    fw_.reset(new Firmware(io_, ads_, reloj_, kv_, con, *phy_));
    fw_->app.attach_hart(fw_->master, fw_->svc);
    fw_->app.attach_modem(fw_->modem);
    fw_->app.attach_writer(fw_->writer);
    fw_->app.begin();
    fw_->app.commands().add("sim", "sim ...", "comandos de la placa virtual (sim help)", cmd_sim_, this);
  }

  void avanzar(uint32_t ms) {
    for (uint32_t k = 0; k < ms; k++) {
      reloj_.t++;
      uint64_t us = (uint64_t)reloj_.t * 1000ull;
      phy_->avanzar(us);          // modo analógico: el lazo hasta este instante
      actualizar_equipos_();
      bus_->avanzar(us);
      for (auto& eq : equipos_) eq->tick(us);
      if (dcs_) dcs_->tick(us);
      fw_->app.tick();
    }
  }

  void ejecutar(const std::string& linea) {
    fw_->app.commands().exec(linea.c_str());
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

  // Una petición a la API del firmware (la usan 'sim api', 'sim navegador' y el servidor web)
  RespuestaWeb api(const PeticionWeb& p) {
    app::HttpRequest rq;
    rq.method = p.metodo.c_str();
    rq.path = p.ruta.c_str();
    rq.query = p.consulta.c_str();
    rq.body = p.cuerpo.c_str();
    app::HttpResponse rs;
    fw_->api.handle(rq, rs);
    RespuestaWeb r;
    r.status = rs.status;
    r.tipo = rs.content_type ? rs.content_type : "";
    r.archivo = rs.filename ? rs.filename : "";
    r.permitir = rs.allow ? rs.allow : "";
    if (rs.data && rs.len) r.cuerpo.assign(rs.data, rs.len);
    if (p.metodo == "HEAD") r.cuerpo.clear();
    return r;
  }
  RespuestaWeb api(const std::string& metodo, const std::string& objetivo, const std::string& cuerpo = "") {
    PeticionWeb p;
    p.metodo = metodo;
    size_t q = objetivo.find('?');
    p.ruta = objetivo.substr(0, q);
    if (q != std::string::npos) p.consulta = objetivo.substr(q + 1);
    p.cuerpo = cuerpo;
    return api(p);
  }

private:
  std::string resolver_ruta_(const std::string& nombre) const {
    if (nombre.find(".json") != std::string::npos) return nombre;
    return dir_ + "/" + nombre + ".json";
  }

  // La corriente del lazo la ponen los equipos; un equipo sin alimentación no contesta.
  void actualizar_equipos_() {
    if (equipos_.empty() && !ana_) return;
    if (!equipos_.empty()) {
      double i = 0;
      for (auto& eq : equipos_) i += eq->dev.actual_ma();
      e_.tx_ma = i;
    }
    Nodos n = resolver(e_);
    bool alimentado = n.i_carga_ma > 1.0;
    for (auto& eq : equipos_) {
      // Al quedarse sin energía el transmisor se apaga: al volver arranca con su salida
      // normal (la corriente fija del cmd 40 no sobrevive a un apagado)
      if (eq->alimentado && !alimentado) { eq->dev.fixed = false; eq->dev.fixed_level = 0; }
      eq->alimentado = alimentado;
    }
    if (ana_) {   // impedancia vista por el transmisor y ganancia TXA->bornes (resultados.txt)
      if (e_.falla == Falla::CORTO) ana_->fijar_lazo(1.0, 0.01);
      else if (n.k1) ana_->fijar_lazo(290, 0.443);
      else if (e_.carga == Carga::LAZO_VIVO) ana_->fijar_lazo(247, 0.348);
      else if (e_.carga == Carga::TX4 && e_.jp2) ana_->fijar_lazo(247, 0.411);
      else if (e_.carga == Carga::RESISTENCIA) ana_->fijar_lazo(e_.r_ohm * 0.988, 0.375);
      else ana_->fijar_lazo(1e6, 0.9);   // bornes al aire: sin carga HART
    }
  }

  EquipoBus* equipo_(const char* s) {
    float f = 0;
    if (!app::parse_float(s, f) || f < 1 || f > (float)equipos_.size()) {
      con.printf("equipo '%s' no existe (1..%u; mira 'sim equipos')\n", s, (unsigned)equipos_.size());
      return nullptr;
    }
    return equipos_[(size_t)f - 1].get();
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
    con.printf("  equipos HART=%u  t=%.3f s  escenario=%s\n", (unsigned)equipos_.size(), reloj_.t / 1000.0,
               escenario_.c_str());
  }

  void equipos_lista_() {
    if (equipos_.empty()) { con.write("[sim] no hay equipos HART en este escenario\n"); return; }
    for (size_t i = 0; i < equipos_.size(); i++) {
      const EquipoBus& q = *equipos_[i];
      const Device& d = q.dev;
      char fija[32] = "";
      if (d.fixed) std::snprintf(fija, sizeof fija, "  FIJA %.3f mA", d.fixed_level);
      con.printf("[sim] equipo %u: dir %u TAG '%s' HART %u ID %06X  PV=%.3f  salida %.3f mA%s%s%s%s%s%s%s  "
                 "peticiones %u respuestas %u bursts %u escrituras %d\n",
                 (unsigned)(i + 1), d.poll, d.tag, d.hart_rev, (unsigned)d.dev_id, d.pv_now(), d.actual_ma(), fija,
                 q.alimentado ? "" : "  SIN ALIMENTACION", q.burst ? "  burst" : "", q.sin_respuesta ? "  sin_respuesta" : "",
                 d.write_protect ? "  protegido" : "", d.locked ? "  bloqueo" : "", d.forced_ma >= 0 ? "  (forzada)" : "",
                 q.peticiones, q.respuestas, q.bursts, d.writes_seen);
    }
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
        "  sim tx <mA>                     corriente del transmisor (con equipos HART: la del equipo 1, forzada)\n"
        "  sim equipos                     equipos HART del escenario\n"
        "  sim pv <equipo> <valor>         PV de un equipo (su corriente la sigue)\n"
        "  sim hart <equipo> sin_respuesta|burst|protegido|bloqueo on|off\n"
        "  sim hart <equipo> checksum|ocupado <n>   las siguientes n respuestas con checksum malo / 'ocupado'\n"
        "  sim hart <equipo> lento <ms>    tiempo de respuesta del equipo (STO = 256 ms)\n"
        "  sim dcs [on|off]                maestro primario (DCS) del escenario: estadisticas\n"
        "  sim bus [reset]                 tramas y choques en el lazo\n"
        "  sim espera [max_ms]             avanza el reloj hasta que termine la operacion HART o la prueba del modem\n"
        "  sim analogico                   canal analogico: senal, ruido, hum, bytes demodulados\n"
        "  sim ruido <mVrms> | sim hum <Vpp> [Hz] | sim senal <mVpp>   (modo analogico)\n"
        "  sim captura <archivo>           guarda la ultima captura de 'cap' (#CAPTURE ... #END)\n"
        "  sim api GET|POST <ruta> [json]  una peticion a la API web (p. ej. sim api GET /api/pv?addr=0)\n"
        "  sim navegador <ms> [dir]        hace lo que la pagina: /api/state y /api/pv cada 300 ms\n"
        "  sim tiempo paso <ms>            avanza el reloj virtual\n"
        "  sim tiempo x1|x10|x<n>          velocidad del reloj en modo interactivo\n");
  }

  void sim_hart_(int argc, char** argv) {
    if (argc < 4) { con.write("uso: sim hart <equipo> <falla> <valor>   (sim help)\n"); return; }
    EquipoBus* q = equipo_(argv[2]);
    if (!q) return;
    const char* what = argv[3];
    bool b = false;
    float f = 0;
    bool tiene_bool = argc >= 5 && on_off(argv[4], b);
    bool tiene_num = argc >= 5 && app::parse_float(argv[4], f) && f >= 0;
    if (app::str_eq(what, "sin_respuesta") && tiene_bool) q->sin_respuesta = b;
    else if (app::str_eq(what, "burst") && tiene_bool) q->burst = b;
    else if (app::str_eq(what, "protegido") && tiene_bool) q->dev.write_protect = b ? 1 : 0;
    else if (app::str_eq(what, "bloqueo") && tiene_bool) q->dev.locked = b;
    else if (app::str_eq(what, "checksum") && tiene_num) q->danar = (int)f;
    else if (app::str_eq(what, "ocupado") && tiene_num) q->dev.busy_next = (int)f;
    else if (app::str_eq(what, "lento") && tiene_num) q->demora_ms = (uint32_t)f;
    else { con.write("uso: sim hart <equipo> sin_respuesta|burst|protegido|bloqueo on|off | checksum|ocupado <n> | lento <ms>\n"); return; }
    con.printf("[sim] equipo %s: %s %s\n", argv[2], what, argv[4]);
  }

  // 'sim api GET /api/state' -> "[api] 200 application/json..." y el cuerpo
  void sim_api_(int argc, char** argv) {
    if (argc < 4) { con.write("uso: sim api GET|POST <ruta[?consulta]> [cuerpo json sin espacios]\n"); return; }
    std::string cuerpo;
    for (int i = 4; i < argc; i++) cuerpo += (i > 4 ? " " : "") + std::string(argv[i]);
    std::string metodo = argv[2];
    for (auto& ch : metodo) ch = (char)std::toupper((unsigned char)ch);
    RespuestaWeb r = api(metodo, argv[3], cuerpo);
    con.printf("[api] %d %s%s%s\n", r.status, r.tipo.c_str(), r.archivo.empty() ? "" : "  archivo=",
               r.archivo.c_str());
    std::string c = r.cuerpo;
    if (c.rfind("\xEF\xBB\xBF", 0) == 0) c.erase(0, 3);   // BOM del CSV
    if (r.tipo.rfind("text/html", 0) == 0) {
      size_t a = c.find("<title>"), b = c.find("</title>");
      con.printf("[api] pagina de %u bytes: %s\n", (unsigned)r.cuerpo.size(),
                 a != std::string::npos && b != std::string::npos ? c.substr(a, b + 8 - a).c_str() : "(sin titulo)");
      return;
    }
    if (!c.empty() && c.back() != '\n') c += '\n';
    con.write(c.c_str());
  }

  // Lo que hace la página con un equipo elegido: /api/state y /api/pv cada 300 ms. Cuenta las
  // veces que llega una PV NUEVA (la mide la página, no el firmware).
  void sim_navegador_(int argc, char** argv) {
    float f = 0;
    if (argc < 3 || !app::parse_float(argv[2], f) || f < 1 || f > 3600000) {
      con.write("uso: sim navegador <ms> [dir]\n");
      return;
    }
    int dir = 0;
    if (argc >= 4 && app::parse_float(argv[3], f) && f >= 0 && f <= 63) dir = (int)f;
    uint32_t ms = (uint32_t)std::atof(argv[2]), fin = reloj_.t + ms;
    uint32_t nuevas = 0, t_primera = 0, t_ultima = 0, pedidas = 0, sin_vivo = 0;
    double ultima = -1;
    std::string resp;
    const std::string pv_q = "/api/pv?addr=" + std::to_string(dir);
    while (reloj_.t < fin) {
      api("GET", "/api/state");
      RespuestaWeb r = api("GET", pv_q);
      pedidas++;
      resp = r.cuerpo;
      JsonPlano j;
      std::string err;
      if (r.status == 200 && j.parse(r.cuerpo, err)) {
        if (!j.booleano("en_vivo", false)) sin_vivo++;
        if (j.tiene("pv.edad_ms")) {
          double t_pv = j.num("t", 0) - j.num("pv.edad_ms", 0);
          if (t_pv != ultima) {
            if (ultima >= 0) {          // la primera solo marca el arranque
              if (!nuevas) t_primera = (uint32_t)ultima;
              nuevas++;
              t_ultima = (uint32_t)t_pv;
            }
            ultima = t_pv;
          }
        }
      }
      avanzar(300);
    }
    double s = (t_ultima > t_primera) ? (t_ultima - t_primera) / 1000.0 : 0.0;
    con.printf("[sim] navegador: %u peticiones /api/pv en %.1f s (%u sin lectura en vivo); la PV cambio %u veces = "
               "%.2f actualizaciones/s\n",
               pedidas, ms / 1000.0, sin_vivo, nuevas, s > 0 ? nuevas / s : 0.0);
    con.write("[sim] navegador: ultima respuesta ");
    con.write(resp.c_str());
    con.write("\n");
  }

  void sim_(int argc, char** argv) {
    if (argc < 2 || app::str_eq(argv[1], "help")) { ayuda_(); return; }
    if (app::str_eq(argv[1], "api")) { sim_api_(argc, argv); return; }
    if (app::str_eq(argv[1], "navegador")) { sim_navegador_(argc, argv); return; }
    const char* c = argv[1];
    bool b = false;
    float f = 0;
    if (app::str_eq(c, "escenario") && argc >= 3) { pendiente_escenario_ = argv[2]; return; }
    if (app::str_eq(c, "reiniciar")) { pendiente_reinicio_ = true; return; }
    if (app::str_eq(c, "estado")) { estado_(); return; }
    if (app::str_eq(c, "equipos")) { equipos_lista_(); return; }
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
      if (!equipos_.empty()) {
        equipos_[0]->dev.forced_ma = f;
        con.printf("[sim] salida del equipo 1 forzada a %.3f mA ('sim pv 1 <valor>' la libera)\n", f);
      } else {
        e_.tx_ma = f;
        con.printf("[sim] transmisor a %.3f mA\n", f);
      }
      return;
    }
    if (app::str_eq(c, "pv") && argc >= 4) {
      EquipoBus* q = equipo_(argv[2]);
      if (q && app::parse_float(argv[3], f)) {
        q->fijar_pv(f);
        con.printf("[sim] equipo %s: PV=%.3f -> salida %.3f mA\n", argv[2], f, q->dev.actual_ma());
      }
      return;
    }
    if (app::str_eq(c, "hart")) { sim_hart_(argc, argv); return; }
    if (app::str_eq(c, "dcs")) {
      if (!dcs_) { con.write("[sim] este escenario no tiene maestro primario (DCS)\n"); return; }
      if (argc >= 3 && on_off(argv[2], b)) dcs_->activo = b;
      con.printf("[sim] DCS (maestro primario, cada %u ms, cmd %u): %s; transacciones %u, OK %u, fallas %u, "
                 "reintentos %u\n",
                 dcs_->periodo_ms, dcs_->cmd, dcs_->activo ? "activo" : "detenido", dcs_->transacciones, dcs_->ok,
                 dcs_->fallas, dcs_->reintentos);
      return;
    }
    if (app::str_eq(c, "bus")) {
      if (argc >= 3 && app::str_eq(argv[2], "reset")) bus_->reiniciar_estadisticas();
      con.printf("[sim] lazo HART: %u tramas, %u choques\n", bus_->tramas, bus_->colisiones);
      return;
    }
    if (app::str_eq(c, "espera")) {
      uint32_t max = 3600000;
      if (argc >= 3 && app::parse_float(argv[2], f) && f > 0) max = (uint32_t)f;
      uint32_t t = 0;
      while ((fw_->svc.busy() || fw_->modem.busy()) && t < max) { avanzar(1); t++; }
      con.printf("[sim] espera: %u ms%s\n", t,
                 (fw_->svc.busy() || fw_->modem.busy()) ? " (la operacion sigue en curso)" : "");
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
    if (app::str_eq(c, "ruido") || app::str_eq(c, "hum") || app::str_eq(c, "senal") || app::str_eq(c, "analogico")) {
      if (!ana_) { con.write("[sim] este escenario usa el canal en modo bytes (sin senal analogica)\n"); return; }
      ConfigAnalogica& k = ana_->cfg;
      if (app::str_eq(c, "ruido") && argc >= 3 && app::parse_float(argv[2], f) && f >= 0) k.ruido_vrms = f / 1000.0;
      else if (app::str_eq(c, "hum") && argc >= 3 && app::parse_float(argv[2], f) && f >= 0) {
        k.hum_vpp = f;
        if (argc >= 4 && app::parse_float(argv[3], f) && f > 0) k.hum_hz = f;
      } else if (app::str_eq(c, "senal") && argc >= 3 && app::parse_float(argv[2], f) && f >= 0) k.senal_mvpp = f;
      else if (!app::str_eq(c, "analogico")) { con.write("uso: sim ruido <mVrms> | sim hum <Vpp> [Hz] | sim senal <mVpp>\n"); return; }
      con.printf("[sim] canal analogico: senal de los equipos %.0f mVpp en el lazo, TX %.3f V/V, ruido %.1f mVrms, "
                 "hum %.2f Vpp a %.0f Hz, ruido ADC %.0f cuentas, reloj ADC %+.2f %%; demodulados %u bytes (%u con error de paridad/marco, %u cortados al caer la portadora)\n",
                 ana_->senal_equipos_vpp() * 1000.0, ana_->tx_ganancia(), k.ruido_vrms * 1000.0, k.hum_vpp, k.hum_hz,
                 k.adc_ruido, k.fs_err * 100.0, ana_->bytes_rx, ana_->bytes_mal, ana_->bytes_cortados);
      return;
    }
    if (app::str_eq(c, "captura") && argc >= 3) {
      size_t a = con.historial.rfind("#CAPTURE");
      size_t b = a == std::string::npos ? a : con.historial.find("#END", a);
      if (a == std::string::npos || b == std::string::npos) { con.write("[sim] no hay una captura completa (usa 'cap 1' y espera)\n"); return; }
      std::filesystem::path ruta(argv[2]);
      if (ruta.has_parent_path()) std::filesystem::create_directories(ruta.parent_path());
      std::ofstream fo(ruta);
      fo << con.historial.substr(a, b + 4 - a) << "\n";
      size_t lineas = (size_t)std::count(con.historial.begin() + (long)a, con.historial.begin() + (long)b, '\n');
      con.printf("[sim] captura guardada en %s (%u lineas)\n", argv[2], (unsigned)lineas);
      return;
    }
    con.write("comando de simulacion no reconocido (escribe 'sim help')\n");
  }

  std::string dir_;
  EstadoPlaca e_;
  RelojVirtual reloj_;
  AdsVirtual ads_;
  PlacaIO io_;
  KvArchivo kv_;
  std::unique_ptr<BusHart> bus_{new BusHart()};
  std::unique_ptr<PhySim> phy_{new PhyBytes(*bus_)};
  PhyAnalogica* ana_ = nullptr;   // = phy_ cuando el escenario es analógico
  std::vector<std::unique_ptr<EquipoBus>> equipos_;
  std::unique_ptr<MaestroDcs> dcs_;
  std::unique_ptr<Firmware> fw_;
  std::string pendiente_escenario_, escenario_;
  bool pendiente_reinicio_ = false;
  double factor_ = 1.0;
};

}  // namespace sim

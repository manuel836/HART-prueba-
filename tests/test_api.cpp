// test_api.cpp — Pruebas unitarias de la API web portable (S3): JsonOut, bitácoras, rutas,
// enclavamientos vistos desde la web, lectura en vivo, exportación y que NINGUNA ruta mande
// algo que no sea una lectura conocida. Con los dobles de tests/fakes_hal.h, la PHY falsa de
// tests/fake_bus.h y el transmisor simulado de sim/devices/.
//   make test   (corre junto con las demás)
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "../firmware/hart_diy/src/app/api.h"
#include "../firmware/hart_diy/src/app/json_out.h"
#include "../firmware/hart_diy/src/app/line_log.h"
#include "../sim/devices/sim_device.h"
#include "fake_bus.h"
#include "fakes_hal.h"

static int g_ok = 0, g_fail = 0;
#define CHECK(c) do { if (c) g_ok++; else { g_fail++; std::printf("  FALLA %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define SECTION(s) std::printf("\n== %s\n", s)

// ------------------------------------------------------- validador de JSON
// Recursivo y estricto (RFC 8259): para verificar que TODAS las respuestas son JSON válido.
struct JsonCheck {
  const char* p;
  const char* end;
  void ws() { while (p < end && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) p++; }
  bool lit(const char* s) { size_t n = strlen(s); if ((size_t)(end - p) < n || strncmp(p, s, n)) return false; p += n; return true; }
  bool str() {
    if (p >= end || *p != '"') return false;
    for (p++; p < end; p++) {
      unsigned char c = (unsigned char)*p;
      if (c == '"') { p++; return true; }
      if (c < 0x20) return false;
      if (c == '\\') {
        p++;
        if (p >= end) return false;
        if (*p == 'u') { for (int i = 0; i < 4; i++) if (++p >= end || !isxdigit((unsigned char)*p)) return false; }
        else if (!strchr("\"\\/bfnrt", *p)) return false;
      }
    }
    return false;
  }
  bool num() {
    const char* s = p;
    if (p < end && *p == '-') p++;
    if (p >= end || !isdigit((unsigned char)*p)) return false;
    if (*p == '0') p++; else while (p < end && isdigit((unsigned char)*p)) p++;
    if (p < end && *p == '.') { p++; if (p >= end || !isdigit((unsigned char)*p)) return false; while (p < end && isdigit((unsigned char)*p)) p++; }
    if (p < end && (*p == 'e' || *p == 'E')) { p++; if (p < end && (*p == '+' || *p == '-')) p++; if (p >= end || !isdigit((unsigned char)*p)) return false; while (p < end && isdigit((unsigned char)*p)) p++; }
    return p > s;
  }
  bool value() {
    ws();
    if (p >= end) return false;
    bool ok;
    if (*p == '{') {
      p++; ws();
      if (p < end && *p == '}') { p++; return true; }
      for (;;) {
        ws(); if (!str()) return false; ws();
        if (p >= end || *p != ':') return false;
        p++;
        if (!value()) return false;
        ws();
        if (p < end && *p == ',') { p++; continue; }
        if (p < end && *p == '}') { p++; return true; }
        return false;
      }
    }
    if (*p == '[') {
      p++; ws();
      if (p < end && *p == ']') { p++; return true; }
      for (;;) {
        if (!value()) return false;
        ws();
        if (p < end && *p == ',') { p++; continue; }
        if (p < end && *p == ']') { p++; return true; }
        return false;
      }
    }
    if (*p == '"') ok = str();
    else if (*p == 't') ok = lit("true");
    else if (*p == 'f') ok = lit("false");
    else if (*p == 'n') ok = lit("null");
    else ok = num();
    return ok;
  }
};
static bool json_valid(const std::string& s) {
  JsonCheck j{s.data(), s.data() + s.size()};
  if (!j.value()) return false;
  j.ws();
  return j.p == j.end;
}
static bool has(const std::string& s, const char* sub) { return s.find(sub) != std::string::npos; }

// ------------------------------------------------------------------ banco
struct Rig {
  FakeBoard board; FakeAds ads; FakeClock clock; MemKv kv; BufCon out;
  app::MessageLog mensajes;
  app::FrameLog tramas;
  app::LogConsole con{out, mensajes, clock};
  app::App app;
  FakeBus bus;
  app::HartMaster master{bus};
  app::DeviceCache cache;
  app::HartService svc{master, cache, con};
  app::ModemTools modem{master, bus, con};
  std::vector<char> buf;
  app::Api api;
  sim::Device dev;
  bool device_on = true;

  struct R { int status = 0; std::string type, file, allow, body; };

  explicit Rig(bool with_hart = true, size_t cap = 24 * 1024)
      : app(board, ads, clock, kv, con), buf(cap), api(app, buf.data(), buf.size()) {
    ads.board = &board;
    if (with_hart) {
      app.attach_hart(master, svc);
      app.attach_modem(modem);
      svc.set_frame_log(&tramas);
      bus.responder = [this](const hart::Frame& f) {
        if (!device_on) return Bytes();
        uint8_t o[300];
        size_t n = dev.respond(f, o, sizeof o);
        return Bytes(o, o + n);
      };
    }
    api.set_logs(&mensajes, &tramas);
    app.begin();
  }
  void run(uint32_t ms) {
    for (uint32_t k = 0; k < ms; k++) { clock.t++; bus.now = clock.t; bus.step(); app.tick(); }
  }
  void run_until_idle(uint32_t max = 120000) {
    for (uint32_t k = 0; k < max && (svc.busy() || master.busy()); k++) run(1);
  }
  R call(const char* method, const char* target, const char* body = "") {
    std::string t(target), path = t, query;
    size_t q = t.find('?');
    if (q != std::string::npos) { path = t.substr(0, q); query = t.substr(q + 1); }
    app::HttpRequest rq;
    rq.method = method; rq.path = path.c_str(); rq.query = query.c_str(); rq.body = body;
    app::HttpResponse rs;
    api.handle(rq, rs);
    R r;
    r.status = rs.status;
    r.type = rs.content_type ? rs.content_type : "";
    r.file = rs.filename ? rs.filename : "";
    r.allow = rs.allow ? rs.allow : "";
    if (rs.data) r.body.assign(rs.data, rs.len);
    return r;
  }
  // banco: K1 abierto = bornes al aire; K1 cerrado = 12 mA y 18.5 V
  void bench() {
    ads.shunt_open = 0; ads.term_open = 0;
    ads.shunt_closed = ma_counts(12.0f); ads.term_closed = v_counts(18.5f);
    run(200);
  }
  // Todas las tramas que mandó el maestro son lecturas de la lista blanca
  bool only_reads_sent() const {
    for (const auto& s : bus.sent) {
      hart::FrameParser p;
      hart::Frame f;
      bool got = false;
      for (uint8_t b : s.second) if (p.push(b, 0, f)) { got = true; break; }
      if (!got || !hart::is_read_command(f.command)) return false;
    }
    return true;
  }
  int sent_cmd(uint8_t cmd, size_t from = 0) const {
    int n = 0;
    for (size_t i = from; i < bus.sent.size(); i++) {
      hart::FrameParser p;
      hart::Frame f;
      for (uint8_t b : bus.sent[i].second) if (p.push(b, 0, f)) { if (f.command == cmd) n++; break; }
    }
    return n;
  }
};

// ---------------------------------------------------------------- pruebas
static void test_json_out() {
  SECTION("JsonOut: comas, anidado, escapes, UTF-8, Latin-1, NaN y desborde");
  char b[256];
  app::JsonOut j(b, sizeof b);
  j.begin_obj().key("a").integer(1).key("b").begin_arr().boolean(true).boolean(false).null().end_arr()
      .key("c").begin_obj().key("d").str("x").end_obj().end_obj();
  CHECK(j.ok() && std::string(b) == "{\"a\":1,\"b\":[true,false,null],\"c\":{\"d\":\"x\"}}");
  app::JsonOut e(b, sizeof b);
  e.str("a\"b\\c\n\x01");
  CHECK(std::string(b) == "\"a\\\"b\\\\c\\n\\u0001\"");
  app::JsonOut u(b, sizeof b);
  u.str("V\xC3\xA1lvula \xC3\xB1 \xE2\x82\xAC");                       // UTF-8 válido: tal cual
  CHECK(std::string(b) == "\"V\xC3\xA1lvula \xC3\xB1 \xE2\x82\xAC\"");
  app::JsonOut bad(b, sizeof b);
  bad.str("\xC3( \xC0\xAF \xED\xA0\x80");                              // roto, overlong, sustituto
  CHECK(std::string(b) == "\"?( ?? ???\"");
  app::JsonOut l(b, sizeof b);
  l.str_latin1("V\xE1lvula \xF1");                                       // TAG largo HART (Latin-1)
  CHECK(std::string(b) == "\"V\xC3\xA1lvula \xC3\xB1\"");
  app::JsonOut n(b, sizeof b);
  n.begin_arr().num(NAN).num(INFINITY).num(-0.0001, 3).num(12.0416, 3).num(1e20, 2).num(500.0).end_arr();
  CHECK(std::string(b) == "[null,null,0.000,12.042,1e+20,500]");
  char small[16];
  app::JsonOut o(small, sizeof small);
  o.begin_obj().key("texto").str("demasiado largo para el bufer").end_obj();
  CHECK(!o.ok() && o.overflow() && std::strlen(small) < sizeof small);
  CHECK(json_valid("{\"a\":[1,2.5e-3,\"x\\u00e1\",null]}") && !json_valid("{\"a\":1,}") && !json_valid("[1 2]"));
}

static void test_args() {
  SECTION("Consulta (?addr=3&fmt=csv) y cuerpo ({\"on\":true,\"max\":15})");
  char v[16];
  uint32_t u = 0;
  CHECK(app::query_get("addr=3&fmt=csv", "fmt", v, sizeof v) && std::string(v) == "csv");
  CHECK(app::query_get_uint("addr=3&fmt=csv", "addr", 63, u) && u == 3);
  CHECK(!app::query_get_uint("addr=70", "addr", 63, u) && !app::query_get_uint("addrx=1", "addr", 63, u));
  CHECK(!app::query_get_uint("addr=", "addr", 63, u) && !app::query_get_uint("addr=1a", "addr", 63, u));
  CHECK(!app::query_get("fmt=csv", "addr", v, sizeof v));
  bool on = false;
  CHECK(app::body_get_bool("{\"on\": true}", "on", on) && on);
  CHECK(app::body_get_bool("{ \"on\" :false }", "on", on) && !on);
  CHECK(!app::body_get_bool("{\"on\":\"si\"}", "on", on) && !app::body_get_bool("", "on", on));
  CHECK(app::body_get_uint("{\"max\":15}", "max", 63, u) && u == 15);
  CHECK(!app::body_get_uint("{\"max\":99}", "max", 63, u) && !app::body_get_uint("{\"max\":-1}", "max", 63, u));
}

static void test_line_log() {
  SECTION("LineLog y LogConsole: anillo, secuencias y UTF-8");
  app::LineLogN<32> g;
  char t[32];
  for (int i = 1; i <= 40; i++) { std::snprintf(t, sizeof t, "linea %d", i); g.add((uint32_t)i, t); }
  CHECK(g.seq() == 40 && g.oldest() == 9 && g.get(8) == nullptr && g.get(41) == nullptr);
  CHECK(g.get(9) && std::string(g.get(9)->text) == "linea 9" && g.get(40)->t == 40);
  std::string largo;
  for (int i = 0; i < 300; i++) largo += "\xC3\xA1";                    // 'á' x 300 (600 bytes)
  g.add(0, largo.c_str());
  const app::LineLog::Line* l = g.get(41);
  CHECK(l && std::strlen(l->text) < (size_t)app::LineLog::LEN && std::strlen(l->text) % 2 == 0);
  FakeClock c; c.t = 77;
  BufCon real;
  app::LineLogN<32> m;
  app::LogConsole lc(real, m, c);
  lc.write("ab");
  lc.write("c\nde\n\n");
  lc.printf("[lazo] %s\n", "x");
  CHECK(real.out == "abc\nde\n\n[lazo] x\n");
  CHECK(m.seq() == 3 && std::string(m.get(1)->text) == "abc" && std::string(m.get(3)->text) == "[lazo] x" && m.get(1)->t == 77);
}

static void test_page_and_errors() {
  SECTION("Pagina, 404, 405 y la API sin el maestro HART");
  Rig r(false);
  Rig::R p = r.call("GET", "/");
  CHECK(p.status == 200 && p.type.rfind("text/html", 0) == 0 && p.body.size() == app::Api::page_len());
  CHECK(has(p.body, "<title>HART DIY</title>") && has(p.body, "NO USAR EN \xC3\x81REAS CLASIFICADAS"));
  CHECK(!has(p.body, "http://") && !has(p.body, "https://") && p.body.size() < 80 * 1024);
  CHECK(r.call("HEAD", "/").status == 200);
  Rig::R s = r.call("GET", "/api/state");
  CHECK(s.status == 200 && json_valid(s.body) && has(s.body, "\"hart\":null") && has(s.body, "\"modo\":\"LAZO\""));
  CHECK(has(s.body, "\"escritura\":{\"dip\":false,\"compilada\":true,\"disponible\":false}"));
  Rig::R nf = r.call("GET", "/api/nada");
  CHECK(nf.status == 404 && json_valid(nf.body) && has(nf.body, "no existe: /api/nada"));
  CHECK(r.call("GET", "/favicon.ico").status == 404);
  Rig::R m = r.call("GET", "/api/power");
  CHECK(m.status == 405 && m.allow == "POST" && json_valid(m.body));
  CHECK(r.call("PUT", "/api/state").status == 405 && r.call("POST", "/").status == 405);
  Rig::R b = r.call("POST", "/api/power", "{}");
  CHECK(b.status == 400 && has(b.body, "falta"));
  Rig::R sc = r.call("POST", "/api/scan", "{\"max\":0}");
  CHECK(sc.status == 409 && has(sc.body, "maestro HART"));
  Rig chico(false, 160);                       // búfer demasiado chico: 500 con mensaje claro
  Rig::R c = chico.call("GET", "/api/state");
  CHECK(c.status == 500 && json_valid(c.body) && has(c.body, "no cabe"));
}

static void test_power_interlocks() {
  SECTION("Modo desde la web: enclavamientos visibles (lazo vivo, 4 hilos) y banco");
  Rig r(false);
  r.ads.term_open = v_counts(24.0f);           // lazo vivo del DCS en bornes
  r.run(200);
  Rig::R a = r.call("POST", "/api/power", "{\"on\":true}");
  CHECK(a.status == 409 && json_valid(a.body) && has(a.body, "\"aceptado\":false") && !r.board.relay);
  CHECK(has(a.body, hart::loop_event_text(hart::LoopEvent::LIVE_LOOP_DETECTED)));
  Rig::R st = r.call("GET", "/api/state");
  CHECK(has(st.body, "\"codigo\":\"LIVE_LOOP_DETECTED\",\"nivel\":\"error\"") && has(st.body, "\"k1\":false"));
  CHECK(has(r.out.out, "[lazo] hay voltaje en bornes"));    // la CLI ve el mismo texto

  r.ads.term_open = v_counts(3.0f);            // 4 hilos con JP2: ya circula corriente
  r.ads.shunt_open = ma_counts(12.0f);
  r.run(200);
  Rig::R b = r.call("POST", "/api/power", "{\"on\":true}");
  CHECK(b.status == 409 && has(b.body, "ACTIVE_SOURCE_DETECTED") && !r.board.relay);

  r.bench();
  Rig::R c = r.call("POST", "/api/power", "{\"on\":true}");
  CHECK(c.status == 200 && has(c.body, "\"aceptado\":true") && has(c.body, "verificando") && r.board.relay);
  CHECK(has(r.call("GET", "/api/meas").body, "\"verificando\":true"));
  r.run(400);
  Rig::R m = r.call("GET", "/api/meas");
  CHECK(json_valid(m.body) && has(m.body, "\"modo\":\"ALIMENTAR\"") && has(m.body, "\"codigo\":\"POWER_ON\"") &&
        has(m.body, "\"verificando\":false") && has(m.body, "\"ma\":12.000") && has(m.body, "\"v\":18.50"));
  CHECK(has(m.body, "\"apagado_auto_s\":1799") || has(m.body, "\"apagado_auto_s\":1800"));
  Rig::R again = r.call("POST", "/api/power", "{\"on\":true}");
  CHECK(again.status == 200 && has(again.body, "\"ya_estaba\":true"));
  Rig::R off = r.call("POST", "/api/power", "{\"on\":false}");
  CHECK(off.status == 200 && !r.board.relay && has(off.body, "\"modo\":\"LAZO\""));
  CHECK(has(r.call("GET", "/api/state").body, "\"codigo\":\"POWER_OFF\""));
}

static void test_scan_device_export() {
  SECTION("Escanear, datos del equipo y exportar (JSON y CSV)");
  Rig r;
  r.bench();
  r.call("POST", "/api/power", "{\"on\":true}");
  r.run(500);
  CHECK(r.call("GET", "/api/pv?addr=0").status == 404);          // antes de escanear
  Rig::R ex0 = r.call("GET", "/api/export?fmt=csv");
  CHECK(ex0.status == 404 && has(ex0.body, "escanea primero"));
  CHECK(r.call("POST", "/api/scan", "{\"max\":64}").status == 400);
  Rig::R s = r.call("POST", "/api/scan", "{\"max\":2}");
  CHECK(s.status == 202 && has(s.body, "\"hasta\":2"));
  r.run(50);
  Rig::R busy = r.call("POST", "/api/scan", "{}");
  CHECK(busy.status == 409 && has(busy.body, "en curso (scan)"));
  CHECK(has(r.call("GET", "/api/scan").body, "\"activo\":true"));
  r.run_until_idle();
  Rig::R g = r.call("GET", "/api/scan");
  CHECK(json_valid(g.body) && has(g.body, "\"activo\":false") && has(g.body, "\"tag\":\"PT-101\"") &&
        has(g.body, "\"id\":\"0x123456\"") && has(g.body, "\"tipo\":\"0x2606\"") && has(g.body, "\"info\":false"));
  CHECK(has(g.body, "scan: 1 equipo(s) en 0..2"));
  CHECK(r.call("GET", "/api/device").status == 400 && r.call("GET", "/api/device?addr=1").status == 404);
  Rig::R d1 = r.call("GET", "/api/device?addr=0");
  CHECK(d1.status == 200 && json_valid(d1.body) && has(d1.body, "\"leyendo\":true") && has(d1.body, "\"rango\":null"));
  r.run_until_idle();
  Rig::R d2 = r.call("GET", "/api/device?addr=0");
  CHECK(json_valid(d2.body) && has(d2.body, "\"info\":true") && has(d2.body, "\"leyendo\":false"));
  CHECK(has(d2.body, "\"tag_largo\":\"PT-101 CALDERA 2 VAPOR\"") && has(d2.body, "\"lrv\":0,\"urv\":1000"));
  CHECK(has(d2.body, "\"unidades\":\"kPa\"") && has(d2.body, "\"funcion\":\"lineal\"") &&
        has(d2.body, "\"serie\":4660") && has(d2.body, "\"fecha\":\"23/11/2026\""));
  // exportar
  Rig::R c = r.call("GET", "/api/export?fmt=csv");
  CHECK(c.status == 200 && c.file == "inventario_hart.csv" && c.type.rfind("text/csv", 0) == 0);
  CHECK(c.body.rfind("\xEF\xBB\xBF\"direccion\",\"tag\",\"long_tag\"", 0) == 0);
  size_t nl = c.body.find("\r\n");
  std::string row = c.body.substr(nl + 2);
  int fields = 1;
  bool inq = false;
  for (char ch : row) { if (ch == '"') inq = !inq; else if (ch == ',' && !inq) fields++; else if (ch == '\r') break; }
  CHECK(fields == 26);
  CHECK(has(row, "0,\"PT-101\",\"PT-101 CALDERA 2 VAPOR\",\"PRESION VAPOR\",\"CALDERA 2 LINEA PRINCIPAL\",\"23/11/2026\",38,\"Rosemount\",\"0x2606\",\"0x123456\",7"));
  CHECK(has(row, ",0,1000,\"kPa\",0.4,\"lineal\",\"alta (upscale)\",\"no protegido\",4660,\"-100 .. 2000 kPa\",12.000,18.50,\"si\""));
  Rig::R jn = r.call("GET", "/api/export?fmt=json");
  CHECK(jn.status == 200 && json_valid(jn.body) && jn.file == "inventario_hart.json");
  CHECK(has(jn.body, "\"tag\":\"PT-101\"") && has(jn.body, "\"ma_medido\":12.000") && has(jn.body, "\"info_completa\":true"));
  CHECK(r.call("GET", "/api/export?fmt=xml").status == 400 && r.call("GET", "/api/export?addr=5").status == 404);
  CHECK(r.call("GET", "/api/export?fmt=csv&addr=0").status == 200);
  CHECK(r.only_reads_sent());
}

static void test_live() {
  SECTION("En vivo: PV >= 2 veces/s con cmd 1, cmd 3 y cmd 2 de vez en cuando; se detiene sola");
  Rig r;
  r.bench();
  r.call("POST", "/api/power", "{\"on\":true}");
  r.run(500);
  r.call("POST", "/api/scan", "{}");
  r.run_until_idle();
  size_t from = r.bus.sent.size();
  // la página: /api/state y /api/pv cada 300 ms durante 20 s
  int updates = 0;
  double last = -1, first_t = 0, last_t = 0;
  std::string pv;
  for (int k = 0; k < 67; k++) {
    r.call("GET", "/api/state");
    Rig::R p = r.call("GET", "/api/pv?addr=0");
    if (!json_valid(p.body)) { CHECK(false); break; }
    size_t a = p.body.find("\"edad_ms\":"), t = p.body.find("\"t\":");
    if (has(p.body, "\"pv\":{") && a != std::string::npos) {
      double tpv = std::atof(p.body.c_str() + t + 4) - std::atof(p.body.c_str() + a + 10);
      if (tpv != last) { if (last >= 0) { if (!updates) first_t = last; updates++; last_t = tpv; } last = tpv; }
    }
    pv = p.body;
    r.run(300);
  }
  double rate = updates / ((last_t - first_t) / 1000.0);
  std::printf("    la pagina vio %d PV nuevas: %.2f por segundo\n", updates, rate);
  CHECK(rate >= 2.0);
  CHECK(has(pv, "\"en_vivo\":true") && has(pv, "\"valor\":812.5") && has(pv, "\"unidades\":\"kPa\""));
  CHECK(has(pv, "\"nombre\":\"SV\",\"valor\":171.2,\"unidades\":\"degC\"") && has(pv, "\"porcentaje\":{\"valor\":"));
  int n1 = r.sent_cmd(1, from), n2 = r.sent_cmd(2, from), n3 = r.sent_cmd(3, from);
  std::printf("    tramas en 20 s: cmd 1 x%d, cmd 3 x%d, cmd 2 x%d\n", n1, n3, n2);
  CHECK(n1 > 30 && n3 >= 4 && n3 <= 6 && n2 >= 2 && n2 <= 3);
  CHECK(has(r.call("GET", "/api/stats").body, "\"activo\":true"));
  // la página se cierra: en HART_LIVE_LEASE_MS deja de transmitir
  r.run(HART_LIVE_LEASE_MS + 800);
  size_t quiet = r.bus.sent.size();
  r.run(3000);
  CHECK(!r.svc.live() && r.bus.sent.size() == quiet);
  CHECK(r.only_reads_sent() && r.bus.aborts == 0);
}

static void test_live_yields() {
  SECTION("En vivo cede el paso a scan/info SIN cortar la trama en el aire");
  Rig r;
  r.bench();
  r.call("POST", "/api/power", "{\"on\":true}");
  r.run(500);
  r.call("POST", "/api/scan", "{}");
  r.run_until_idle();
  r.call("GET", "/api/pv?addr=0");
  // espera a que el maestro esté TRANSMITIENDO una petición en vivo
  int k = 0;
  while (!r.bus.tx_busy() && k++ < 5000) r.run(1);
  CHECK(r.bus.tx_busy() && r.svc.live());
  float pv_before = 0; uint8_t u = 0; uint32_t t_before = 0;
  r.cache.get(0)->pv(pv_before, u, t_before);
  Rig::R s = r.call("POST", "/api/scan", "{\"max\":0}");
  CHECK(s.status == 202 && !r.svc.live());
  r.run_until_idle();
  CHECK(r.bus.aborts == 0);                       // ninguna trama truncada en el lazo
  CHECK(has(r.call("GET", "/api/scan").body, "scan: 1 equipo(s) en 0..0"));
  // con el equipo que deja de contestar: la página lo ve como error, la consola avisa una vez
  r.device_on = false;
  for (int i = 0; i < 25; i++) { r.call("GET", "/api/pv?addr=0"); r.run(400); }
  Rig::R p = r.call("GET", "/api/pv?addr=0");
  CHECK(has(p.body, "sin respuesta (3 intentos)") && !has(p.body, "\"fallas_seguidas\":0"));
  CHECK(has(r.out.out, "[hart] en vivo: dir 0 cmd ") && has(r.out.out, ": sin respuesta (3 intentos)\nRevisa"));
  r.device_on = true;
  for (int i = 0; i < 10; i++) { r.call("GET", "/api/pv?addr=0"); r.run(400); }
  CHECK(has(r.call("GET", "/api/pv?addr=0").body, "\"fallas_seguidas\":0") && has(r.out.out, "responde de nuevo"));
  CHECK(r.only_reads_sent());
}

static void test_sniff_and_logs() {
  SECTION("Escucha (no transmite) y bitacoras /api/sniff y /api/log");
  Rig r;
  r.bench();
  r.call("POST", "/api/power", "{\"on\":true}");
  r.run(500);
  r.call("POST", "/api/scan", "{}");
  r.run_until_idle();
  Rig::R on = r.call("POST", "/api/sniff", "{\"on\":true}");
  CHECK(on.status == 200 && has(on.body, "\"escucha\":true") && r.svc.sniffing());
  size_t n = r.bus.sent.size();
  for (int i = 0; i < 10; i++) {
    Rig::R p = r.call("GET", "/api/pv?addr=0");
    CHECK(has(p.body, "\"en_vivo\":false") && has(p.body, "\"ocupado\":\"escucha\""));
    r.run(300);
  }
  CHECK(r.bus.sent.size() == n);                  // la escucha jamás transmite
  Rig::R sc = r.call("POST", "/api/scan", "{}");
  CHECK(sc.status == 409 && has(sc.body, "modo escucha"));
  CHECK(has(r.call("GET", "/api/state").body, "\"escucha\":true"));
  CHECK(r.call("POST", "/api/sniff", "{\"on\":false}").status == 200 && !r.svc.sniffing());
  // tramas: el eco de nuestra petición y la respuesta del equipo, descritas
  Rig::R fr = r.call("GET", "/api/sniff?since=0");
  CHECK(fr.status == 200 && json_valid(fr.body) && has(fr.body, "\"eco\":true") && has(fr.body, "\"eco\":false"));
  CHECK(has(fr.body, "STX(maestro->equipo)") && has(fr.body, "ACK(equipo->maestro)") && has(fr.body, "cmd0: fabricante=0x26"));
  uint32_t seq = r.tramas.seq();
  char q[48];
  std::snprintf(q, sizeof q, "/api/sniff?since=%u", (unsigned)seq);
  CHECK(has(r.call("GET", q).body, "\"tramas\":[]"));
  CHECK(r.call("GET", "/api/sniff?since=x").status == 400);
  // los mismos mensajes que la CLI
  Rig::R lg = r.call("GET", "/api/log?since=0");
  CHECK(json_valid(lg.body) && has(lg.body, "[lazo] lazo alimentado por la placa") && has(lg.body, "[hart] scan: 1 equipo(s)"));
  CHECK(has(lg.body, "modo escucha ACTIVADO"));
  // muchas tramas: se pierden las viejas y se dice cuántas
  for (int i = 0; i < 6; i++) { r.call("GET", "/api/pv?addr=0"); r.run(2000); }
  Rig::R lost = r.call("GET", "/api/sniff?since=0");
  CHECK(json_valid(lost.body) && !has(lost.body, "\"perdidas\":0"));
  Rig::R stp = r.call("POST", "/api/stop", "{}");
  CHECK(stp.status == 200 && json_valid(stp.body));
  Rig::R stt = r.call("GET", "/api/stats");
  CHECK(json_valid(stt.body) && has(stt.body, "\"rol\":\"secundario\"") && has(stt.body, "\"ads1115_fallas\":0"));
  CHECK(r.only_reads_sent());
}

static void test_latin1_and_multidrop() {
  SECTION("TAG largo en Latin-1 sale en UTF-8; multidrop no compara la corriente");
  Rig r;
  std::strcpy(r.dev.long_tag, "V\xE1lvula FV-12 \xD1");          // ISO Latin-1
  r.dev.poll = 2;
  r.dev.loop_current_on = false;
  r.bench();
  r.call("POST", "/api/power", "{\"on\":true}");
  r.run(500);
  r.call("POST", "/api/scan", "{\"max\":3}");
  r.run_until_idle();
  r.call("GET", "/api/device?addr=2");
  r.run_until_idle();
  Rig::R d = r.call("GET", "/api/device?addr=2");
  CHECK(json_valid(d.body) && has(d.body, "\"tag_largo\":\"V\xC3\xA1lvula FV-12 \xC3\x91\""));
  Rig::R c = r.call("GET", "/api/export?fmt=csv");
  CHECK(has(c.body, "\"V\xC3\xA1lvula FV-12 \xC3\x91\"") && has(c.body, "2,\"PT-101\""));
  r.call("GET", "/api/pv?addr=2");
  r.run(2000);
  Rig::R p = r.call("GET", "/api/pv?addr=2");
  CHECK(has(p.body, "\"comparable\":false") && has(p.body, "multidrop"));
  CHECK(r.only_reads_sent());
}

// ------------------------------------------------------------------- S4
static void test_body_text() {
  SECTION("Cuerpo: texto, escapes y flotantes");
  char t[32];
  float f = 0;
  CHECK(app::body_get_text("{\"wifi_ssid\":\"Taller \\\"A\\\"\"}", "wifi_ssid", t, sizeof t) && std::string(t) == "Taller \"A\"");
  CHECK(app::body_get_text("{\"x\":\"a\\u0041\\/b\"}", "x", t, sizeof t) && std::string(t) == "aA/b");
  CHECK(!app::body_get_text("{\"x\":\"\\u00e1\"}", "x", t, sizeof t));          // fuera de ASCII escapado
  CHECK(!app::body_get_text("{\"x\":\"sin cerrar}", "x", t, sizeof t));
  CHECK(app::body_get_text("{\"tx_amp\": 55 }", "tx_amp", t, sizeof t) && std::string(t) == "55");
  CHECK(app::body_get_float("{\"ref1\":4.000,\"ref2\":2e1}", "ref2", f) && std::fabs(f - 20.0f) < 1e-6f);
  CHECK(!app::body_get_float("{\"ref1\":\"cuatro\"}", "ref1", f) && !app::body_get_float("{}", "ref1", f));
}

static void test_settings_api() {
  SECTION("Ajustes por la API: todo o nada, la clave del WiFi nunca sale, maestro pendiente");
  Rig r;
  Rig::R g = r.call("GET", "/api/settings");
  CHECK(g.status == 200 && json_valid(g.body) && has(g.body, "\"tx_amp\":46") && has(g.body, "\"wifi_clave_de_fabrica\":true"));
  CHECK(has(g.body, "\"rangos\":{\"tx_amp\":[30,70]") && has(g.body, "\"tx_250_ohm\":425") && !has(g.body, WIFI_AP_PASS));
  Rig::R a = r.call("POST", "/api/settings", "{\"tx_amp\":55,\"maestro\":\"primario\"}");
  CHECK(a.status == 200 && has(a.body, "\"guardado\":true,\"cambiados\":2") && r.master.primary() && r.kv.m["tx_amp"] == "55");
  Rig::R b = r.call("POST", "/api/settings", "{\"tx_amp\":60,\"cd_on\":999}");     // todo o nada
  CHECK(b.status == 400 && has(b.body, "cd_on debe ser") && r.app.settings().tx_amp == 55);
  Rig::R c = r.call("POST", "/api/settings", "{\"cd_on\":150,\"cd_off\":145}");
  CHECK(c.status == 400 && has(c.body, "al menos 10 cuentas abajo") && r.app.settings().cd_on == HART_CD_ON_COUNTS);
  CHECK(r.call("POST", "/api/settings", "{\"cd_on\":200,\"cd_off\":170}").status == 200 && r.app.settings().cd_off == 170);
  CHECK(r.call("POST", "/api/settings", "{}").status == 400);
  CHECK(r.call("POST", "/api/settings", "{\"tx_amp\":\"x\"}").status == 400);
  Rig::R w = r.call("POST", "/api/settings", "{\"wifi_ssid\":\"Taller \\\"A\\\"\",\"wifi_clave\":\"Mantenimiento2026\"}");
  CHECK(w.status == 200 && json_valid(w.body) && has(w.body, "\"wifi_ssid\":\"Taller \\\"A\\\"\""));
  CHECK(has(w.body, "\"wifi_clave_de_fabrica\":false") && !has(w.body, "Mantenimiento2026"));
  CHECK(!has(r.call("GET", "/api/settings").body, "Mantenimiento2026") && !has(r.call("GET", "/api/state").body, "Mantenimiento2026"));
  CHECK(has(r.call("GET", "/api/state").body, "\"ajustes\":{\"wifi_clave_de_fabrica\":false}"));
  CHECK(r.call("POST", "/api/settings", "{\"wifi_clave\":\"corta\"}").status == 400);
  // de fábrica (la calibración no cambia)
  Rig::R f = r.call("POST", "/api/settings/fabrica", "{}");
  CHECK(f.status == 200 && has(f.body, "\"tx_amp\":46") && has(f.body, "\"maestro\":\"secundario\"") && !r.master.primary());
  CHECK(r.call("GET", "/api/settings/fabrica").status == 405);
  // maestro primario con una transacción en curso: se aplica al quedar libre
  r.bench();
  r.call("POST", "/api/power", "{\"on\":true}");
  r.run(500);
  r.call("POST", "/api/scan", "{}");
  r.run(30);
  CHECK(r.master.busy());
  Rig::R p = r.call("POST", "/api/settings", "{\"maestro\":\"primario\"}");
  CHECK(p.status == 200 && has(p.body, "\"aplicado\":false") && !r.master.primary());
  r.run_until_idle();
  r.run(5);
  CHECK(r.master.primary() && has(r.call("GET", "/api/settings").body, "\"aplicado\":true"));
  CHECK(r.only_reads_sent());
}

static void test_cal_api() {
  SECTION("Calibracion por la API: iniciar, siguiente, cancelar, borrar");
  Rig r;
  auto set_ma = [&](float real) { r.ads.shunt_closed = ma_counts(real * 1.01f + 0.02f); };
  r.ads.term_closed = v_counts(18.6f);
  set_ma(4.0f);
  r.run(200);
  r.call("POST", "/api/power", "{\"on\":true}");
  r.run(500);
  Rig::R g = r.call("GET", "/api/cal");
  CHECK(g.status == 200 && json_valid(g.body) && has(g.body, "\"activa\":false") && has(g.body, "\"de_fabrica\":true"));
  CHECK(r.call("POST", "/api/cal", "{}").status == 400);
  CHECK(r.call("POST", "/api/cal", "{\"accion\":\"bailar\"}").status == 400);
  CHECK(r.call("POST", "/api/cal", "{\"accion\":\"iniciar\",\"tipo\":\"mA\",\"ref1\":4,\"ref2\":20}").status == 400);
  CHECK(r.call("POST", "/api/cal", "{\"accion\":\"iniciar\",\"tipo\":\"ma\",\"ref1\":4}").status == 400);
  Rig::R sep = r.call("POST", "/api/cal", "{\"accion\":\"iniciar\",\"tipo\":\"ma\",\"ref1\":4,\"ref2\":5}");
  CHECK(sep.status == 409 && has(sep.body, "separados al menos 4 mA"));
  CHECK(r.call("POST", "/api/cal", "{\"accion\":\"siguiente\"}").status == 409);
  Rig::R i = r.call("POST", "/api/cal", "{\"accion\":\"iniciar\",\"tipo\":\"ma\",\"ref1\":4.000,\"ref2\":20.000}");
  CHECK(i.status == 202 && has(i.body, "\"paso\":\"midiendo_1\"") && has(i.body, "\"de\":16"));
  CHECK(has(r.call("GET", "/api/state").body, "\"cal\":{\"activa\":true"));
  r.run(400);
  Rig::R e = r.call("GET", "/api/cal");
  CHECK(has(e.body, "\"paso\":\"esperando\"") && has(e.body, "\"crudo1\":4.06") && has(e.body, "punto 1: la placa mide"));
  set_ma(20.0f);
  r.run(200);
  CHECK(r.call("POST", "/api/cal", "{\"accion\":\"siguiente\"}").status == 202);
  r.run(400);
  Rig::R d = r.call("GET", "/api/cal");
  CHECK(json_valid(d.body) && has(d.body, "\"activa\":false") && has(d.body, "calibracion de mA guardada") &&
        has(d.body, "\"de_fabrica\":false"));
  set_ma(12.0f);
  r.run(200);
  CHECK(has(r.call("GET", "/api/meas").body, "\"ma\":12.000"));      // ± 0.01 mA despues de calibrar
  CHECK(r.call("POST", "/api/cal", "{\"accion\":\"cancelar\"}").status == 409);
  CHECK(r.call("POST", "/api/cal", "{\"accion\":\"iniciar\",\"tipo\":\"v\",\"ref1\":21,\"ref2\":16}").status == 202);
  Rig::R x = r.call("POST", "/api/cal", "{\"accion\":\"cancelar\"}");
  CHECK(x.status == 200 && has(x.body, "cancelada por el usuario"));
  Rig::R z = r.call("POST", "/api/cal", "{\"accion\":\"borrar\"}");
  CHECK(z.status == 200 && has(z.body, "\"de_fabrica\":true") && r.app.meas().cal().ma_gain == 1.0f);
}

static void test_level_and_log_api() {
  SECTION("Nivel en mVpp y bitacora (paginada y en texto)");
  Rig r;
  Rig::R n0 = r.call("GET", "/api/level");
  CHECK(n0.status == 200 && has(n0.body, "\"midiendo\":false,\"resultado\":null"));
  CHECK(r.call("POST", "/api/level", "{\"s\":11}").status == 400);
  CHECK(r.call("POST", "/api/level", "{\"s\":1}").status == 202);
  Rig::R busy = r.call("POST", "/api/level", "{}");
  CHECK(busy.status == 409 && has(busy.body, "ya se esta midiendo"));
  CHECK(has(r.call("GET", "/api/level").body, "\"midiendo\":true"));
  r.run(1100);
  Rig::R n1 = r.call("GET", "/api/level");
  CHECK(json_valid(n1.body) && has(n1.body, "\"midiendo\":false,\"resultado\":{\"seq\":1") &&
        has(n1.body, "\"portadora_pct\":0") && has(n1.body, "\"cd_on_mvpp\":100"));
  CHECK(has(r.out.out, "umbrales ON 165 / OFF 140"));
  r.call("POST", "/api/settings", "{\"cd_on\":200,\"cd_off\":180}");
  r.call("POST", "/api/level", "{\"s\":1}");
  r.run(1100);
  CHECK(has(r.call("GET", "/api/level").body, "\"cd_on_mvpp\":121") && has(r.out.out, "umbrales ON 200 / OFF 180"));
  // bitácora: 70 líneas -> páginas de 40
  for (int i = 0; i < 70; i++) r.app.cli().exec("meas");
  uint32_t first = r.mensajes.oldest();
  char q[48];
  std::snprintf(q, sizeof q, "/api/log?since=%u", (unsigned)(first - 1));
  Rig::R p1 = r.call("GET", q);
  CHECK(json_valid(p1.body) && has(p1.body, "\"mas\":true"));
  size_t a = p1.body.find("\"seq\":");
  uint32_t s1 = (uint32_t)std::atoi(p1.body.c_str() + a + 6);
  CHECK(s1 == first + 39);
  std::snprintf(q, sizeof q, "/api/log?since=%u", (unsigned)s1);
  Rig::R p2 = r.call("GET", q);
  CHECK(json_valid(p2.body) && has(p2.body, "\"mas\":false"));
  Rig::R t = r.call("GET", "/api/log?fmt=txt");
  CHECK(t.status == 200 && t.type.rfind("text/plain", 0) == 0 && t.file == "bitacora_hart.txt");
  CHECK(t.body.rfind("Bitacora HART DIY", 0) == 0 && has(t.body, "  I=") && has(t.body, "\r\nt="));
  int lines = 0;
  for (char ch : t.body) lines += ch == '\n';
  CHECK(lines == 1 + (int)(r.mensajes.seq() - r.mensajes.oldest() + 1));   // encabezado + todas (caben)
  Rig vacia(false);
  vacia.mensajes.clear();
  CHECK(vacia.call("GET", "/api/log?fmt=txt").status == 404);
  Rig chico(true, 4096);            // con un búfer chico se omiten las viejas y se dice
  for (int i = 0; i < 60; i++) chico.app.cli().exec("meas");
  Rig::R tc = chico.call("GET", "/api/log?fmt=txt");
  CHECK(tc.status == 200 && has(tc.body, "lineas viejas: no caben") && tc.body.size() < 4096);
}

int main() {
  test_json_out();
  test_args();
  test_line_log();
  test_page_and_errors();
  test_power_interlocks();
  test_scan_device_export();
  test_live();
  test_live_yields();
  test_sniff_and_logs();
  test_latin1_and_multidrop();
  test_body_text();
  test_settings_api();
  test_cal_api();
  test_level_and_log_api();
  std::printf("\nRESULTADO (api): %d verificaciones OK, %d fallas\n", g_ok, g_fail);
  return g_fail == 0 ? 0 : 1;
}

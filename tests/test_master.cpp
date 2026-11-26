// test_master.cpp — Pruebas unitarias de app::HartMaster y app::HartService (S2) con una PHY
// falsa de tiempos controlados y el transmisor simulado de sim/devices/.
//   make test   (corre junto con hart_tests, app_tests y sketch_check)
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>
#include "../firmware/hart_diy/src/app/hart_master.h"
#include "../firmware/hart_diy/src/app/hart_service.h"
#include "../firmware/hart_diy/src/app/modem_tools.h"
#include "../sim/devices/sim_device.h"

static int g_ok = 0, g_fail = 0;
#define CHECK(c) do { if (c) g_ok++; else { g_fail++; std::printf("  FALLA %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define SECTION(s) std::printf("\n== %s\n", s)

using app::HartMaster;
typedef std::vector<uint8_t> Bytes;

// ------------------------------------------------- PHY falsa con tiempos simples
// Cada trama ocupa el lazo de t0 a t0 + dur; sus bytes llegan juntos al terminar.
struct FakeBus : hal::HartPhy {
  struct Tx { uint32_t t0, t1; Bytes b; bool ours, delivered; };
  std::vector<Tx> air;
  std::vector<std::pair<uint32_t, Bytes>> sent;          // (instante, trama) que mandó el maestro
  std::function<Bytes(const hart::Frame&)> responder;     // el equipo: respuesta o vacío
  std::vector<std::pair<uint8_t, uint8_t>> rx;
  uint32_t now = 0, resp_delay = 20;
  bool forced_carrier = false;
  bool no_own_echo = false, corrupt_own_echo = false;   // para la autoprueba de eco
  hart::FrameParser parser;
  hart::Frame frame;

  static uint32_t dur(size_t n) { return (uint32_t)(n * 11000 / 1200) + 3; }
  void put(uint32_t t0, const Bytes& b, bool ours) { air.push_back({t0, t0 + dur(b.size()), b, ours, false}); }

  bool send(const uint8_t* f, size_t n) override {
    if (tx_busy()) return false;
    Bytes b(f, f + n);
    sent.push_back({now, b});
    put(now, b, true);
    return true;
  }
  bool tx_busy() override {
    for (auto& t : air) if (t.ours && now < t.t1) return true;
    return false;
  }
  void abort_tx() override { for (auto& t : air) if (t.ours && now < t.t1) { t.t1 = now; t.b.clear(); } }
  bool read_byte(uint8_t& v, uint8_t& fl) override {
    if (rx.empty()) return false;
    v = rx.front().first; fl = rx.front().second; rx.erase(rx.begin());
    return true;
  }
  bool carrier() override {
    if (forced_carrier) return true;
    for (auto& t : air) if (now >= t.t0 && now < t.t1 + 1) return true;
    return false;
  }
  float carrier_amplitude() override { return 0; }
  float adc_rate_hz() override { return 38400; }
  bool start_capture(size_t) override { return false; }
  size_t read_capture(uint16_t*, size_t) override { return 0; }
  bool capturing() override { return false; }
  bool start_tone(uint16_t, uint32_t) override { return false; }

  void step() {
    for (size_t i = 0; i < air.size(); i++) {
      Tx& t = air[i];
      if (t.delivered || now < t.t1) continue;
      t.delivered = true;
      if (!(t.ours && no_own_echo))
        for (uint8_t b : t.b) rx.push_back({b, (uint8_t)(t.ours && corrupt_own_echo ? hart::RX_PARITY_ERR : 0)});
      if (!t.ours || !responder) continue;
      for (uint8_t b : t.b) {                              // el equipo oye nuestra petición
        if (!parser.push(b, 0, frame)) continue;
        Bytes r = responder(frame);
        if (!r.empty()) put(t.t1 + resp_delay, r, false);
      }
      parser.carrier_lost();
    }
  }
};

struct Rig {
  FakeBus bus;
  HartMaster m{bus};
  sim::Device dev;
  int corrupt = 0, busy = 0, comm_err = 0;
  Rig() {
    bus.responder = [this](const hart::Frame& f) {
      uint8_t out[300];
      if (busy > 0) { busy--; dev.busy_next = 1; }
      size_t n = dev.respond(f, out, sizeof out);
      Bytes r(out, out + n);
      if (n && comm_err > 0) {                             // el equipo recibió mal nuestra trama
        comm_err--;
        size_t d = 0; while (r[d] == 0xFF) d++;
        size_t st = d + 1 + (f.addr.is_long ? 5 : 1) + 2;  // primer byte de estado
        r[st] = 0x88; uint8_t x = 0; for (size_t i = d; i + 1 < r.size(); i++) x ^= r[i]; r.back() = x;
      }
      if (n && corrupt > 0) { corrupt--; r.back() ^= 0x5A; }
      return r;
    };
  }
  void run(uint32_t ms) { for (uint32_t k = 0; k < ms; k++) { bus.now++; bus.step(); m.tick(bus.now); } }
  bool run_until_done(uint32_t max = 20000) {
    for (uint32_t k = 0; k < max && !m.done(); k++) run(1);
    return m.done();
  }
};

static int preambles_of(const Bytes& b) { int n = 0; while (n < (int)b.size() && b[n] == 0xFF) n++; return n; }

static Bytes ack_frame(const hart::Address& a, uint8_t cmd, uint8_t rc = 0) {
  uint8_t out[64], st[2] = {rc, 0};
  size_t n = hart::build_frame(out, sizeof out, 5, hart::FrameType::ACK, a, cmd, nullptr, 0, st);
  return Bytes(out, out + n);
}

// ------------------------------------------------------------------ pruebas
static void test_read_whitelist() {
  SECTION("Solo lecturas conocidas (CLAUDE.md 2.1)");
  CHECK(app::is_known_read_command(0) && app::is_known_read_command(3) && app::is_known_read_command(48));
  CHECK(app::is_known_read_command(13) && app::is_known_read_command(20) && app::is_known_read_command(50));
  CHECK(!app::is_known_read_command(6) && !app::is_known_read_command(18) && !app::is_known_read_command(40));
  CHECK(!app::is_known_read_command(39) && !app::is_known_read_command(71) && !app::is_known_read_command(109));
  CHECK(!app::is_known_read_command(130) && !app::is_known_read_command(254) && !app::is_known_read_command(255));
  Rig r;
  CHECK(!r.m.request(hart::Address::polling(0, false), 18));   // escritura
  CHECK(!r.m.request(hart::Address::polling(0, false), 39));   // no es lectura conocida
  CHECK(r.m.stats().refused == 2 && r.bus.sent.empty());
}

static void test_basic_transaction() {
  SECTION("Transaccion: silencio de arranque, preambulos, eco y respuesta");
  Rig r;
  CHECK(r.m.request(hart::Address::polling(0, true), 0));      // pide primario: el maestro lo corrige
  CHECK(r.run_until_done() && r.m.result() == HartMaster::Result::OK && r.m.attempts() == 1);
  CHECK(r.bus.sent.size() == 1 && r.bus.sent[0].first >= HART_RT1_SECONDARY_MS);   // sin turno: RT1 de silencio
  const Bytes& req = r.bus.sent[0].second;
  CHECK(preambles_of(req) == 10);                               // dirección de sondeo: 10 preámbulos
  CHECK((req[preambles_of(req) + 1] & 0x80) == 0);              // maestro secundario
  CHECK(r.m.stats().own_echoes == 1 && r.m.response().response_code() == 0);
  hart::Cmd0 c0;
  CHECK(hart::decode_cmd0(r.m.response().payload(), r.m.response().payload_len(), c0) && c0.device_id == 0x123456);
  std::printf("    cmd 0 mandado a los %u ms con %d preambulos; eco descartado\n", r.bus.sent[0].first, preambles_of(req));

  // Con dirección larga se usan los preámbulos que pidió el equipo
  hart::Address la = r.dev.long_address(false);
  r.m.clear();
  uint32_t t_end = r.bus.now;
  CHECK(r.m.request(la, 3) && r.run_until_done() && r.m.result() == HartMaster::Result::OK);
  CHECK(preambles_of(r.bus.sent.back().second) == 5);
  // Tras una respuesta a NOSOTROS se deja RT2 + margen al otro maestro
  CHECK(r.bus.sent.back().first - t_end >= HART_RT2_MS + HART_TOKEN_MARGIN_MS);
  r.dev.preambles = 8;
  r.m.clear();
  CHECK(r.m.request(hart::Address::polling(0, false), 0) && r.run_until_done());
  r.m.clear();
  CHECK(r.m.request(la, 1) && r.run_until_done() && preambles_of(r.bus.sent.back().second) == 8);
}

static void test_retries() {
  SECTION("Reintentos: sin respuesta, checksum malo, error de comunicacion, ocupado");
  {
    Rig r;
    r.bus.responder = nullptr;
    CHECK(r.m.request(hart::Address::polling(0, false), 0) && r.run_until_done());
    CHECK(r.m.result() == HartMaster::Result::NO_RESPONSE && r.m.attempts() == 3 && r.bus.sent.size() == 3);
    CHECK(r.bus.sent[1].first - r.bus.sent[0].first >= HART_RESPONSE_TIMEOUT_MS);
    std::printf("    sin respuesta: 3 intentos, %u ms entre el 1o y el 2o\n", r.bus.sent[1].first - r.bus.sent[0].first);
  }
  {
    Rig r;
    r.corrupt = 1;
    CHECK(r.m.request(hart::Address::polling(0, false), 0) && r.run_until_done());
    CHECK(r.m.result() == HartMaster::Result::OK && r.m.attempts() == 2 && r.m.stats().bad_frames == 1);
    r.m.clear();
    r.corrupt = 5;
    CHECK(r.m.request(hart::Address::polling(0, false), 0) && r.run_until_done());
    CHECK(r.m.result() == HartMaster::Result::BAD_FRAME && r.m.attempts() == 3);
  }
  {
    Rig r;
    r.comm_err = 1;
    CHECK(r.m.request(hart::Address::polling(0, false), 0) && r.run_until_done());
    CHECK(r.m.result() == HartMaster::Result::OK && r.m.attempts() == 2 && r.m.stats().comm_errors == 1);
  }
  {
    Rig r;
    r.busy = 2;
    CHECK(r.m.request(hart::Address::polling(0, false), 0) && r.run_until_done());
    CHECK(r.m.result() == HartMaster::Result::OK && r.m.attempts() == 3 && r.m.stats().busy == 2);
    r.m.clear();
    r.busy = 9;
    CHECK(r.m.request(hart::Address::polling(0, false), 0) && r.run_until_done());
    CHECK(r.m.result() == HartMaster::Result::DEVICE_BUSY);
  }
  {
    Rig r;   // código 64: la transacción salió bien; el código lo interpreta quien pidió
    CHECK(r.m.request(r.dev.long_address(false), 50) && r.run_until_done());
    CHECK(r.m.result() == HartMaster::Result::OK && r.m.attempts() == 1 && r.m.response().response_code() == 64);
  }
}

static void test_bus_turns() {
  SECTION("Turno en el lazo: portadora, otro maestro y burst");
  hart::Address dev_p = sim::Device().long_address(true);    // respuestas al maestro primario
  hart::Address dev_s = sim::Device().long_address(false);
  {
    Rig r;   // con portadora no se transmite nunca
    r.bus.forced_carrier = true;
    CHECK(r.m.request(dev_s, 3));
    r.run(2000);
    CHECK(r.bus.sent.empty() && r.m.busy());
    r.bus.forced_carrier = false;
    CHECK(r.run_until_done() && r.m.result() == HartMaster::Result::OK);
  }
  {
    Rig r;   // respuesta al PRIMARIO -> nuestro turno dentro de RT2
    r.run(1000);
    r.bus.put(r.bus.now, ack_frame(dev_p, 3), false);
    uint32_t t_end = r.bus.air.back().t1;   // último instante con portadora
    CHECK(r.m.request(dev_s, 1));
    r.run(400);
    CHECK(r.bus.sent.size() == 1);
    uint32_t dt = r.bus.sent.empty() ? 0 : r.bus.sent[0].first - t_end;
    CHECK(dt >= HART_IDLE_BEFORE_TX_MS && dt <= HART_RT2_MS);
    std::printf("    tras una respuesta al primario: transmite a los %u ms (turno: <= %u ms)\n", dt, HART_RT2_MS);
  }
  {
    Rig r;   // petición del PRIMARIO sin respuesta -> esperar RT1 de silencio
    r.bus.responder = nullptr;
    r.run(1000);
    uint8_t out[64];
    size_t n = hart::build_frame(out, sizeof out, 5, hart::FrameType::STX, dev_p, 3, nullptr, 0);
    r.bus.put(r.bus.now, Bytes(out, out + n), false);
    uint32_t t_end = r.bus.air.back().t1;   // último instante con portadora
    CHECK(r.m.request(dev_s, 1));
    r.run(800);
    CHECK(!r.bus.sent.empty() && r.bus.sent[0].first - t_end >= HART_RT1_SECONDARY_MS);
  }
  {
    Rig r;   // burst con NUESTRO bit -> turno; con el del primario -> esperar
    r.run(1000);
    uint8_t out[64], st[2] = {0, 0};
    hart::Address b = dev_p; b.b[0] |= 0x40;
    size_t n = hart::build_frame(out, sizeof out, 5, hart::FrameType::BACK, b, 3, nullptr, 0, st);
    r.bus.put(r.bus.now, Bytes(out, out + n), false);
    uint32_t t_end = r.bus.air.back().t1;   // último instante con portadora
    CHECK(r.m.request(dev_s, 1));
    r.run(250);
    CHECK(r.bus.sent.empty());                                  // turno del primario: no habla
    hart::Address bs = dev_s; bs.b[0] |= 0x40;
    n = hart::build_frame(out, sizeof out, 5, hart::FrameType::BACK, bs, 3, nullptr, 0, st);
    r.bus.put(r.bus.now, Bytes(out, out + n), false);
    t_end = r.bus.air.back().t1;
    r.run(200);
    CHECK(r.bus.sent.size() == 1 && r.bus.sent[0].first - t_end <= HART_RT2_MS);
    CHECK(r.m.stats().burst_frames == 2);
  }
  {
    Rig r;   // respuesta larga: el timeout cuenta hasta que EMPIEZA (no hasta que termina)
    r.bus.resp_delay = 200;
    r.dev.resp_preambles = 20;                                  // trama de respuesta de ~500 ms
    CHECK(r.m.request(r.dev.long_address(false), 20) && r.run_until_done());
    CHECK(r.m.result() == HartMaster::Result::OK && r.m.attempts() == 1);
  }
}

static void test_listen_only() {
  SECTION("Modo escucha: jamas transmite");
  Rig r;
  CHECK(r.m.request(hart::Address::polling(0, false), 0));
  r.m.set_listen_only(true);                                    // cancela lo que estaba en curso
  CHECK(r.m.done() && r.m.result() == HartMaster::Result::CANCELLED);
  r.m.clear();
  CHECK(!r.m.request(hart::Address::polling(0, false), 0));
  r.run(3000);
  CHECK(r.bus.sent.empty());
  // ...pero sigue oyendo y reportando
  int seen = 0;
  r.m.set_listener([](void* c, const hart::Frame&, bool, uint32_t) { (*(int*)c)++; }, &seen);
  r.bus.put(r.bus.now, ack_frame(sim::Device().long_address(true), 3), false);
  r.run(300);
  CHECK(seen == 1 && r.bus.sent.empty());
  r.m.set_listen_only(false);
  CHECK(r.m.request(hart::Address::polling(0, false), 0) && r.run_until_done());
}

struct BufCon : hal::Console {
  std::string out;
  void write(const char* s) override { out += s; }
  int read_char() override { return -1; }
  bool has(const char* s) const { return out.find(s) != std::string::npos; }
};

static void test_service() {
  SECTION("HartService: scan, info, pv, raw");
  Rig r;
  app::DeviceCache cache;
  BufCon con;
  app::HartService s(r.m, cache, con);
  auto run_svc = [&](uint32_t max) {
    for (uint32_t k = 0; k < max && (k == 0 || s.busy()); k++) { r.bus.now++; r.bus.step(); r.m.tick(r.bus.now); s.tick(r.bus.now); }
  };
  CHECK(s.start_scan(0));
  run_svc(20000);
  CHECK(!s.busy() && cache.count() == 1 && con.has("TAG 'PT-101'") && con.has("1 equipo(s)"));
  CHECK(s.start_info(0));
  run_svc(20000);
  CHECK(con.has("rango: 0.000 .. 1000.000 kPa") && con.has("TAG largo: 'PT-101 CALDERA 2 VAPOR'"));
  CHECK(s.start_pv(0));
  run_svc(20000);
  CHECK(con.has("PV=812.500 kPa") && con.has("I=17.000 mA") && con.has("%=81.25"));
  con.out.clear();
  CHECK(!s.start_raw(0, 18, nullptr, 0) && con.has("ESCRITURA"));
  CHECK(!s.start_raw(0, 39, nullptr, 0) && con.has("no es una lectura conocida"));
  CHECK(s.start_raw(0, 50, nullptr, 0));
  run_svc(20000);
  CHECK(con.has("rc 64 (comando no implementado)"));
  // Sin equipo: pista clara
  Rig r2;
  r2.bus.responder = nullptr;
  app::DeviceCache c2;
  BufCon con2;
  app::HartService s2(r2.m, c2, con2);
  CHECK(s2.start_scan(0));
  for (uint32_t k = 0; k < 20000 && s2.busy(); k++) { r2.bus.now++; r2.bus.step(); r2.m.tick(r2.bus.now); s2.tick(r2.bus.now); }
  CHECK(con2.has("ningun equipo respondio") && c2.count() == 0);
}

static void test_echo_test() {
  SECTION("Autoprueba de eco (selftest): cmd 11 de difusion, sin respuesta de nadie");
  {
    Rig r;
    CHECK(r.m.echo_test() && r.run_until_done());
    CHECK(r.m.result() == HartMaster::Result::OK && r.m.attempts() == 1 && r.bus.sent.size() == 1);
    hart::FrameParser p; hart::Frame f; bool got = false;
    for (uint8_t b : r.bus.sent[0].second) got = p.push(b, 0, f) || got;
    CHECK(got && f.is_request() && f.command == 11 && f.addr.is_long && f.byte_count == 6);
    CHECK(f.addr.b[1] == 0 && f.addr.b[2] == 0 && f.addr.b[3] == 0 && f.addr.b[4] == 0);   // difusión
    char tag[9]; hart::unpack_ascii(f.data, 6, tag);
    CHECK(std::strcmp(tag, "#SELFTST") == 0);
    CHECK(r.dev.writes_seen == 0);                                // es una lectura: nadie escribe nada
  }
  {
    Rig r;   // sin eco: el receptor no oye nuestra trama
    r.bus.no_own_echo = true;
    CHECK(r.m.echo_test() && r.run_until_done() && r.m.result() == HartMaster::Result::NO_RESPONSE);
    CHECK(r.bus.sent.size() == 1);                                // la autoprueba no reintenta
  }
  {
    Rig r;   // eco con errores de paridad
    r.bus.corrupt_own_echo = true;
    CHECK(r.m.echo_test() && r.run_until_done() && r.m.result() == HartMaster::Result::BAD_FRAME);
  }
  {
    Rig r;   // modo escucha: no transmite
    r.m.set_listen_only(true);
    CHECK(!r.m.echo_test() && r.bus.sent.empty());
  }
}

static void test_modem_tools() {
  SECTION("ModemTools: fs, selftest y lo que una PHY sin muestras no puede hacer");
  Rig r;
  BufCon con;
  app::ModemTools t(r.m, r.bus, con);
  auto run = [&](uint32_t max) {
    for (uint32_t k = 0; k < max; k++) { r.bus.now++; r.bus.step(); r.m.tick(r.bus.now); t.tick(r.bus.now); if (!t.busy()) break; }
  };
  t.report_fs();
  CHECK(con.has("38400.0 Hz medidos") && con.has("+0.00 %") && !con.has("AVISO"));
  CHECK(!t.start_tone(1200, 500) && con.has("no genera tonos"));
  CHECK(!t.start_capture(1000) && con.has("no entrega muestras"));
  CHECK(t.start_selftest(5));
  CHECK(!t.start_selftest(5) && con.has("hay una prueba en curso"));
  run(20000);
  CHECK(!t.busy() && con.has("selftest: 5/5 ecos correctos (0 con errores, 0 sin eco)"));
  r.bus.corrupt_own_echo = true;
  con.out.clear();
  CHECK(t.start_selftest(3));
  run(20000);
  CHECK(con.has("selftest: 0/3 ecos correctos (3 con errores, 0 sin eco)") && con.has("revisa la amplitud de TX"));
  r.m.set_listen_only(true);
  con.out.clear();
  CHECK(!t.start_selftest(3) && con.has("modo escucha activo"));
  CHECK(std::fabs(app::ModemTools::counts_to_mvpp(165) - 100.0f) < 0.1f);   // umbral ON = ~100 mVpp
}

int main() {
  std::printf("Pruebas del maestro HART (src/app/hart_master, hart_service, modem_tools) v%s\n", HART_CORE_VERSION);
  test_read_whitelist();
  test_basic_transaction();
  test_retries();
  test_bus_turns();
  test_listen_only();
  test_service();
  test_echo_test();
  test_modem_tools();
  std::printf("\nRESULTADO (maestro): %d verificaciones OK, %d fallas\n", g_ok, g_fail);
  return g_fail == 0 ? 0 : 1;
}

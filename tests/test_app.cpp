// test_app.cpp — Pruebas unitarias de la aplicación portable (firmware/hart_diy/src/app)
// con dobles de prueba simples de src/hal/ (sin el modelo de la placa virtual).
//   make test   (las corre junto con hart_tests y sketch_check)
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include "../firmware/hart_diy/src/app/app.h"
#include "../firmware/hart_diy/src/app/settings.h"

static int g_ok = 0, g_fail = 0;
#define CHECK(c) do { if (c) g_ok++; else { g_fail++; std::printf("  FALLA %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define SECTION(s) std::printf("\n== %s\n", s)

using hal::MeasChannel;
using hal::MeasStatus;

// ---------------------------------------------------------------- dobles
struct FakeBoard : hal::BoardIO {
  std::vector<std::string> log;
  bool relay = false, level_high = true, led = false;
  void set_relay(bool on) override { relay = on; log.push_back(on ? "relay1" : "relay0"); }
  bool write_enable_level() override { return level_high; }
  void set_led(bool on) override { led = on; }
};

// ADS1115 falso: cuentas según el relevador (lazo sin K1 / con K1) o una secuencia fija.
struct FakeAds : hal::MeasIO {
  const FakeBoard* board = nullptr;
  int16_t shunt_open = 0, term_open = 0;      // K1 abierto
  int16_t shunt_closed = 0, term_closed = 0;  // K1 cerrado
  std::vector<int16_t> seq_shunt, seq_term;   // si no están vacías, mandan
  size_t i_shunt = 0, i_term = 0;
  bool fail = false, busy_forever = false;
  MeasChannel ch = MeasChannel::SHUNT;
  int starts = 0;
  bool start(MeasChannel c) override { if (fail) return false; ch = c; starts++; return true; }
  MeasStatus fetch(int16_t& counts) override {
    if (fail) return MeasStatus::FAILED;
    if (busy_forever) return MeasStatus::BUSY;
    bool closed = board && board->relay;
    if (ch == MeasChannel::SHUNT) {
      if (!seq_shunt.empty()) counts = seq_shunt[i_shunt++ % seq_shunt.size()];
      else counts = closed ? shunt_closed : shunt_open;
    } else {
      if (!seq_term.empty()) counts = seq_term[i_term++ % seq_term.size()];
      else counts = closed ? term_closed : term_open;
    }
    return MeasStatus::READY;
  }
};

struct FakeClock : hal::Clock { uint32_t t = 0; uint32_t now_ms() override { return t; } };

struct MemKv : hal::KvStore {
  std::map<std::string, std::string> m;
  int commits = 0;
  bool get_float(const char* k, float& v) override {
    auto it = m.find(k); if (it == m.end()) return false; v = std::strtof(it->second.c_str(), nullptr); return true;
  }
  bool set_float(const char* k, float v) override { char b[32]; std::snprintf(b, sizeof b, "%.9g", (double)v); m[k] = b; return true; }
  bool get_int(const char* k, int32_t& v) override {
    auto it = m.find(k); if (it == m.end()) return false; v = std::atoi(it->second.c_str()); return true;
  }
  bool set_int(const char* k, int32_t v) override { m[k] = std::to_string(v); return true; }
  bool get_str(const char* k, char* o, size_t n) override {
    auto it = m.find(k); if (it == m.end()) return false; std::snprintf(o, n, "%s", it->second.c_str()); return true;
  }
  bool set_str(const char* k, const char* v) override { m[k] = v; return true; }
  bool erase(const char* k) override { m.erase(k); return true; }
  bool commit() override { commits++; return true; }
};

struct BufCon : hal::Console {
  std::string out;
  void write(const char* s) override { out += s; }
  int read_char() override { return -1; }
  bool has(const char* s) const { return out.find(s) != std::string::npos; }
};

// Cuentas para un valor físico (inversas de las escalas nominales de config.h)
static int16_t ma_counts(float ma) { return (int16_t)std::lround(ma / 1000.0f * 10.0f / (0.256f / 32768.0f)); }
static int16_t v_counts(float v) { return (int16_t)std::lround(-v / 48.0f / (2.048f / 32768.0f)); }   // AIN2−AIN3

struct Rig {
  FakeBoard board; FakeAds ads; FakeClock clock; MemKv kv; BufCon con;
  app::App app;
  explicit Rig(const app::AppConfig& c = app::default_app_config()) : app(board, ads, clock, kv, con, c) { ads.board = &board; }
  void run(uint32_t ms) { for (uint32_t k = 0; k < ms; k++) { clock.t++; app.tick(); } }
  void cmd(const char* s) { con.out.clear(); app.cli().exec(s); }
};

// ---------------------------------------------------------------- pruebas
static void test_config() {
  SECTION("Configuracion por defecto = config.h");
  app::AppConfig c = app::default_app_config();
  CHECK(std::fabs(c.loop.live_v - LOOP_LIVE_V) < 1e-6f);
  CHECK(std::fabs(c.loop.overcurrent_ma - LOOP_OVERCURRENT_MA) < 1e-6f);
  CHECK(c.auto_off_ms == (uint32_t)LOOP_AUTO_OFF_MIN * 60000u);
  CHECK(std::fabs(c.cal.shunt_ohm - MEAS_SHUNT_OHM) < 1e-6f && std::fabs(c.cal.divider - MEAS_DIVIDER) < 1e-6f);
  CHECK(c.poll_ms == 100);
}

static void test_boot() {
  SECTION("Arranque: K1 abierto antes que nada");
  Rig r;
  r.board.relay = true;          // estado basura antes de begin()
  r.app.begin();
  CHECK(!r.board.log.empty() && r.board.log[0] == "relay0" && !r.board.relay);
  CHECK(r.app.loop().mode() == hart::LoopMode::LAZO);
  CHECK(r.con.has("modo LAZO (K1 abierto)") && r.con.has("de fabrica"));
}

static void test_meas() {
  SECTION("Medicion: signo de V, promedio de 4 y falla del ADS1115");
  Rig r;
  r.app.begin();
  r.ads.term_open = v_counts(21.30f);           // AIN2−AIN3 negativo con LAZO+ arriba
  r.ads.shunt_open = ma_counts(12.0f);
  CHECK(r.ads.term_open < 0);
  r.run(40);
  CHECK(!r.app.meas().ok());                     // todavía no se llenan 4 lecturas por canal
  r.run(100);
  hart::LoopMeasurement m;
  CHECK(r.app.meas().get(m) && m.ok);
  CHECK(std::fabs(m.terminal_v - 21.30f) < 0.01f);   // V positivo: −(AIN2−AIN3)·48
  CHECK(std::fabs(m.loop_ma - 12.0f) < 0.001f);
  std::printf("    V=%.3f V  I=%.4f mA\n", m.terminal_v, m.loop_ma);

  // Promedio móvil de 4: 100, 104, 96, 100 -> 100 cuentas
  Rig p;
  p.app.begin();
  p.ads.seq_shunt = {100, 104, 96, 100};
  p.ads.seq_term = {-1000};
  p.run(200);
  float expect = hart::shunt_counts_to_ma(100, 0.256f, hart::MeasCal());
  CHECK(std::fabs(p.app.meas().raw_ma() - expect) < 1e-5f);

  // −32768 no se desborda al invertir el signo
  Rig s;
  s.app.begin();
  s.ads.term_open = -32768;
  s.run(200);
  CHECK(s.app.meas().get(m) && m.terminal_v > 95.0f);

  // ADS1115 que no responde: sin medición; se recupera solo
  r.ads.fail = true;
  r.run(20);
  CHECK(!r.app.meas().ok() && r.app.meas().failures() > 0);
  r.ads.fail = false;
  r.run(250);
  CHECK(r.app.meas().ok());
  // Conversión que nunca termina -> falla por tiempo
  r.ads.busy_forever = true;
  r.run(120);
  CHECK(!r.app.meas().ok());
  r.ads.busy_forever = false;
  r.run(250);
  CHECK(r.app.meas().ok());
}

static void test_write_switch() {
  SECTION("DIP ESCRITURA con antirrebote");
  app::WriteSwitch w(50);
  CHECK(!w.on());
  CHECK(!w.update(true, 0));                       // ALTO = OFF
  CHECK(!w.update(false, 10) && !w.update(false, 30));   // pulso de 20 ms
  CHECK(!w.update(true, 30) && !w.update(true, 200) && !w.on());
  CHECK(!w.update(false, 300) && !w.update(false, 349) && !w.on());
  CHECK(w.update(false, 350) && w.on());           // 50 ms estable -> ON
  CHECK(!w.update(false, 400) && w.on());
  CHECK(!w.update(true, 500) && w.update(true, 550) && !w.on());
  Rig r;
  r.app.begin();
  r.board.level_high = false;
  r.run(100);
  CHECK(r.app.write_switch_on() && r.con.has("interruptor ESCRITURA en ON"));
}

static void test_power_cli() {
  SECTION("power on|off con los textos de loop_event_text()");
  {   // lazo vivo
    Rig r;
    r.app.begin();
    r.ads.term_open = v_counts(21.0f);
    r.run(200);
    r.cmd("power on");
    CHECK(r.con.has(hart::loop_event_text(hart::LoopEvent::LIVE_LOOP_DETECTED)) && !r.board.relay);
  }
  {   // sin medición
    Rig r;
    r.app.begin();
    r.ads.fail = true;
    r.run(200);
    r.cmd("power on");
    CHECK(r.con.has(hart::loop_event_text(hart::LoopEvent::MEAS_FAIL)) && !r.board.relay);
  }
  {   // alimenta, avisa y apaga
    Rig r;
    r.app.begin();
    r.ads.shunt_closed = ma_counts(12.0f);
    r.ads.term_closed = v_counts(18.6f);
    r.run(200);
    r.cmd("power on");
    CHECK(r.board.relay && r.con.has("verificando"));
    r.con.out.clear();
    r.run(500);
    CHECK(r.con.has(hart::loop_event_text(hart::LoopEvent::POWER_ON)) && r.app.loop().powered());
    r.cmd("meas");
    CHECK(r.con.has("I=12.000 mA") && r.con.has("V=18.60 V") && r.con.has("modo=ALIMENTAR"));
    r.cmd("power on");
    CHECK(r.con.has("ya esta en modo ALIMENTAR"));
    r.cmd("power off");
    CHECK(r.con.has(hart::loop_event_text(hart::LoopEvent::POWER_OFF)) && !r.board.relay);
    r.cmd("power off");
    CHECK(r.con.has("ya esta en modo LAZO"));
  }
  {   // K1 no cierra (ARMAR 24V en OFF): no aparece voltaje
    Rig r;
    r.app.begin();
    r.run(200);
    r.cmd("power on");
    r.con.out.clear();
    r.run(500);
    CHECK(r.con.has(hart::loop_event_text(hart::LoopEvent::NO_SUPPLY_OR_NOT_ARMED)) && !r.board.relay);
  }
}

static void test_auto_off() {
  SECTION("Apagado automatico sin uso");
  app::AppConfig c = app::default_app_config();
  c.auto_off_ms = 5000;
  Rig r(c);
  r.app.begin();
  r.ads.shunt_closed = ma_counts(12.0f);
  r.ads.term_closed = v_counts(18.6f);
  r.run(200);
  r.cmd("power on");
  r.run(3000);
  r.cmd("meas");                 // el uso reinicia la cuenta
  r.run(4000);
  CHECK(r.app.loop().powered());
  r.con.out.clear();
  r.run(1200);
  CHECK(!r.app.loop().powered() && !r.board.relay && r.con.has("apagado automatico"));
}

static void test_cal() {
  SECTION("Calibracion de 2 puntos (cal ma / cal v / cal sig)");
  Rig r;
  r.app.begin();
  // la placa lee 1 % alto con +0.02 mA de offset
  auto set_ma = [&](float real) { r.ads.shunt_closed = ma_counts(real * 1.01f + 0.02f); };
  r.ads.term_closed = v_counts(18.6f);
  set_ma(4.0f);
  r.run(200);
  r.cmd("power on");
  r.run(500);
  r.cmd("cal sig");
  CHECK(r.con.has("no hay calibracion en curso"));
  r.cmd("cal ma 4 5");
  CHECK(r.con.has("separados al menos"));
  r.cmd("cal ma 4,000 20,000");                   // acepta coma decimal
  CHECK(r.con.has("midiendo el punto 1") && r.app.calibrating());
  r.cmd("cal ma 4 20");
  CHECK(r.con.has("ya hay una calibracion en curso"));
  r.cmd("cal sig");
  CHECK(r.con.has("espera"));
  r.run(400);
  CHECK(r.con.has("[cal] punto 1"));
  set_ma(20.0f);
  r.run(200);
  r.cmd("cal sig");
  r.run(400);
  CHECK(r.con.has("calibracion de mA guardada") && !r.app.calibrating());
  CHECK(r.kv.m.count(APP_KEY_CAL_MA_GAIN) == 1 && r.kv.commits > 0);
  hart::LoopMeasurement m;
  set_ma(4.0f); r.run(200); r.app.meas().get(m);
  CHECK(std::fabs(m.loop_ma - 4.0f) < 0.002f);
  set_ma(20.0f); r.run(200); r.app.meas().get(m);
  CHECK(std::fabs(m.loop_ma - 20.0f) < 0.002f);
  set_ma(12.0f); r.run(200); r.app.meas().get(m);
  CHECK(std::fabs(m.loop_ma - 12.0f) < 0.002f);
  std::printf("    despues de cal ma: 12 mA reales -> %.4f mA\n", m.loop_ma);

  // Puntos iguales: no se guarda
  r.con.out.clear();
  r.cmd("cal v 21.3 15.9");
  r.run(400);
  r.cmd("cal sig");
  r.run(400);
  CHECK(r.con.has("casi la misma lectura") && !r.app.calibrating());
  CHECK(r.kv.m.count(APP_KEY_CAL_V_GAIN) == 1);   // la de mA ya guardó las 4 claves
  float vg = 0; r.kv.get_float(APP_KEY_CAL_V_GAIN, vg);
  CHECK(std::fabs(vg - 1.0f) < 1e-6f);

  // Ganancia absurda (patrón mal conectado): no se guarda
  r.con.out.clear();
  r.ads.term_closed = v_counts(18.0f);
  r.run(200);
  r.cmd("cal v 21.3 15.9");
  r.run(400);
  r.ads.term_closed = v_counts(16.0f);           // la placa ve 2 V de cambio, el patrón 5.4 V
  r.run(200);
  r.cmd("cal sig");
  r.run(400);
  CHECK(r.con.has("fuera de 0.5-1.5") && !r.app.calibrating());

  // Cancelar
  r.cmd("cal v 21.3 15.9");
  r.cmd("cal cancel");
  CHECK(r.con.has("cancelada por el usuario") && !r.app.calibrating());

  // Sin corriente en el shunt (modo LAZO): cal ma se cancela
  r.cmd("power off");
  r.run(200);
  r.cmd("cal ma 4 20");
  r.run(400);
  CHECK(r.con.has("no circula corriente por el shunt"));

  // La calibración se carga al reiniciar; 'cal borrar' vuelve a la de fábrica
  app::App otra(r.board, r.ads, r.clock, r.kv, r.con);
  r.con.out.clear();
  otra.begin();
  CHECK(r.con.has("Calibracion de mA/V: guardada") && std::fabs(otra.meas().cal().ma_gain - 1.0f) > 0.005f);
  otra.cli().exec("cal borrar");
  CHECK(std::fabs(otra.meas().cal().ma_gain - 1.0f) < 1e-6f);
}

static void test_settings() {
  SECTION("Ajustes en KvStore");
  MemKv kv;
  hart::MeasCal c;
  CHECK(!app::load_meas_cal(kv, c) && c.ma_gain == 1.0f);
  c.ma_gain = 0.99f; c.ma_offset = 0.012f; c.v_gain = 1.004f; c.v_offset = -0.05f;
  CHECK(app::save_meas_cal(kv, c));
  hart::MeasCal d;
  CHECK(app::load_meas_cal(kv, d) && std::fabs(d.ma_gain - 0.99f) < 1e-6f && std::fabs(d.v_offset + 0.05f) < 1e-6f);
  kv.set_float(APP_KEY_CAL_MA_GAIN, 5.0f);       // corrupta: se ignora y queda la de fábrica
  CHECK(!app::load_meas_cal(kv, d) && d.ma_gain == 1.0f && d.v_gain == 1.0f);
  CHECK(std::strlen(APP_KEY_CAL_MA_OFFSET) <= 15);
}

static void test_cli() {
  SECTION("CLI");
  Rig r;
  r.app.begin();
  r.cmd("xyz");
  CHECK(r.con.has("comando desconocido"));
  r.cmd("help");
  CHECK(r.con.has("meas") && r.con.has("power on|off") && r.con.has("cal ma|v"));
  r.cmd("   ");
  CHECK(r.con.out.empty());
  r.cmd("POWER");
  CHECK(r.con.has("modo LAZO"));
  float f = 0;
  CHECK(app::parse_float("4,5", f) && std::fabs(f - 4.5f) < 1e-6f);
  CHECK(!app::parse_float("4x", f) && !app::parse_float("", f));
  // feed(): arma la línea letra por letra
  r.con.out.clear();
  for (const char* p = "meas\r\n"; *p; p++) r.app.cli().feed(*p);
  CHECK(r.con.has("modo=LAZO"));
}

int main() {
  std::printf("Pruebas de la aplicacion portable (src/app) v%s\n", HART_CORE_VERSION);
  test_config();
  test_boot();
  test_meas();
  test_write_switch();
  test_power_cli();
  test_auto_off();
  test_cal();
  test_settings();
  test_cli();
  std::printf("\nRESULTADO (app): %d verificaciones OK, %d fallas\n", g_ok, g_fail);
  return g_fail == 0 ? 0 : 1;
}

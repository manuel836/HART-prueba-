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

#include "fakes_hal.h"

struct Rig {
  FakeBoard board; FakeAds ads; FakeClock clock; MemKv kv; BufCon con;
  app::App app;
  explicit Rig(const app::AppConfig& c = app::default_app_config()) : app(board, ads, clock, kv, con, c) { ads.board = &board; }
  void run(uint32_t ms) { for (uint32_t k = 0; k < ms; k++) { clock.t++; app.tick(); } }
  void cmd(const char* s) { con.out.clear(); app.commands().exec(s); }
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
  otra.commands().exec("cal borrar");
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

static void test_settings_s4() {
  SECTION("Ajustes S4: rangos, umbrales juntos, carga con valores danados y set");
  char why[220];
  app::Settings s;
  CHECK(s.tx_amp == HART_DAC_AMPLITUDE && s.dac_center == HART_DAC_CENTER && s.cd_on == HART_CD_ON_COUNTS &&
        s.cd_off == HART_CD_OFF_COUNTS && !s.primary && std::string(s.wifi_ssid) == WIFI_AP_SSID && s.default_pass());
  CHECK(app::settings_set(s, "tx_amp", "60", why, sizeof why) && s.tx_amp == 60);
  CHECK(!app::settings_set(s, "tx_amp", "71", why, sizeof why) && std::string(why).find("30 a 70") != std::string::npos);
  CHECK(!app::settings_set(s, "tx_amp", "5x", why, sizeof why) && s.tx_amp == 60);
  CHECK(!app::settings_set(s, "dac_centro", "79", why, sizeof why) && app::settings_set(s, "DAC_CENTRO", "110", why, sizeof why));
  CHECK(app::settings_set(s, "maestro", "primario", why, sizeof why) && s.primary);
  CHECK(!app::settings_set(s, "maestro", "jefe", why, sizeof why) && s.primary);
  CHECK(!app::settings_set(s, "wifi_clave", "corta", why, sizeof why) && s.default_pass());
  CHECK(!app::settings_set(s, "wifi_clave", "contrase\xC3\xB1" "a1", why, sizeof why));   // no ASCII
  CHECK(app::settings_set(s, "wifi_clave", "Mantenimiento2026", why, sizeof why) && !s.default_pass());
  CHECK(!app::settings_set(s, "wifi_ssid", "", why, sizeof why) && app::settings_set(s, "wifi_ssid", "HART DIY Taller", why, sizeof why));
  CHECK(!app::settings_set(s, "volumen", "3", why, sizeof why) && std::string(why).find("no existe") != std::string::npos);
  // umbrales: cada uno en su rango y OFF al menos 10 abajo de ON (o los dos juntos con 'cd')
  app::Settings t;
  CHECK(app::settings_set(t, "cd_off", "200", why, sizeof why) && !app::settings_check(t, why, sizeof why));
  CHECK(std::string(why).find("set cd <on> <off>") != std::string::npos);
  t = app::Settings();
  CHECK(app::settings_set(t, "cd", "300 260", why, sizeof why) && t.cd_on == 300 && t.cd_off == 260 &&
        app::settings_check(t, why, sizeof why));
  CHECK(!app::settings_set(t, "cd", "300", why, sizeof why) && !app::settings_set(t, "cd", "400 300", why, sizeof why));
  CHECK(t.cd_on == 300 && t.cd_off == 260);
  // guardar / cargar / valores dañados / borrar
  MemKv kv;
  app::Settings u;
  CHECK(app::settings_load(kv, u) == 0);
  CHECK(app::settings_save(kv, s) && kv.m.count(APP_KEY_WIFI_PASS) == 1);
  app::Settings v;
  CHECK(app::settings_load(kv, v) == 7 && v.tx_amp == 60 && v.dac_center == 110 && v.primary &&
        std::string(v.wifi_ssid) == "HART DIY Taller" && !v.default_pass());
  kv.set_int(APP_KEY_TX_AMP, 200);              // dañado: queda de fábrica
  kv.set_int(APP_KEY_CD_OFF, 300);              // combinación inválida con cd_on 165: umbrales de fábrica
  CHECK(app::settings_load(kv, v) == 6 && v.tx_amp == HART_DAC_AMPLITUDE && v.cd_on == HART_CD_ON_COUNTS &&
        v.cd_off == HART_CD_OFF_COUNTS);
  CHECK(app::settings_erase(kv) && app::settings_load(kv, v) == 0 && kv.m.count(APP_KEY_CAL_MA_GAIN) == 0);
  const char* keys[] = {APP_KEY_TX_AMP, APP_KEY_DAC_CENTER, APP_KEY_CD_ON, APP_KEY_CD_OFF, APP_KEY_PRIMARY,
                        APP_KEY_WIFI_SSID, APP_KEY_WIFI_PASS};
  bool short_keys = true;
  for (const char* k : keys) short_keys = short_keys && std::strlen(k) <= 15;
  CHECK(short_keys);

  // por la CLI: se guarda, sobrevive a reiniciar y la clave nunca se imprime
  Rig r;
  r.app.begin();
  r.cmd("set");
  CHECK(r.con.has("tx_amp      46") && r.con.has("DE FABRICA: cambiala"));
  r.cmd("set tx_amp 75");
  CHECK(r.con.has("30 a 70") && r.app.settings().tx_amp == HART_DAC_AMPLITUDE);
  r.cmd("set tx_amp 55");
  CHECK(r.con.has("tx_amp = 55: guardado") && r.app.settings().tx_amp == 55);
  r.cmd("set wifi_clave Mantenimiento2026");
  CHECK(r.con.has("wifi_clave cambiada (17 caracteres)") && !r.con.has("Mantenimiento2026"));
  r.cmd("set");
  CHECK(r.con.has("configurada (no se muestra)") && !r.con.has("Mantenimiento2026"));
  r.cmd("set maestro primario");
  CHECK(r.con.has("AVISO: como maestro PRIMARIO"));
  app::App otra(r.board, r.ads, r.clock, r.kv, r.con);
  r.con.out.clear();
  otra.begin();
  CHECK(r.con.has("ajustes guardados: tx_amp 55") && otra.settings().primary && otra.settings().tx_amp == 55);
  otra.commands().exec("set fabrica");
  CHECK(otra.settings().tx_amp == HART_DAC_AMPLITUDE && !otra.settings().primary && otra.settings().default_pass());
  r.con.out.clear();
  app::App tercera(r.board, r.ads, r.clock, r.kv, r.con);
  tercera.begin();
  CHECK(!r.con.has("ajustes guardados"));
}

static void test_cal_methods() {
  SECTION("Calibracion por metodos (lo que usa la API): mismos textos que la CLI");
  Rig r;
  r.app.begin();
  auto set_ma = [&](float real) { r.ads.shunt_closed = ma_counts(real * 1.01f + 0.02f); };
  r.ads.term_closed = v_counts(18.6f);
  set_ma(4.0f);
  r.run(200);
  r.cmd("power on");
  r.run(500);
  char why[220];
  CHECK(!r.app.cal_next(why, sizeof why) && std::string(why).find("no hay calibracion en curso") == 0);
  CHECK(!r.app.cal_begin(true, 4.0f, 5.0f, why, sizeof why) && std::string(why).find("separados al menos 4 mA") != std::string::npos);
  CHECK(!r.app.cal_begin(true, 4.0f, 30.0f, why, sizeof why) && std::string(why).find("entre 0 y 25 mA") != std::string::npos);
  CHECK(!r.app.cal_begin(false, NAN, 20.0f, why, sizeof why));
  CHECK(!r.app.cal_cancel());
  CHECK(r.app.cal_begin(true, 4.0f, 20.0f, why, sizeof why) && r.app.calibrating());
  app::App::CalView v = r.app.cal_view();
  CHECK(v.kind == app::App::CalKind::CURRENT && v.step == app::App::CalStep::CAPTURE_1 && v.need == 16);
  CHECK(!r.app.cal_begin(true, 4.0f, 20.0f, why, sizeof why) && std::string(why).find("ya hay una calibracion") == 0);
  CHECK(!r.app.cal_next(why, sizeof why) && std::string(why) == "espera: se esta midiendo un punto");
  uint32_t seq = r.app.cal_message_seq();
  r.run(400);
  CHECK(r.app.cal_view().step == app::App::CalStep::WAIT_USER && r.app.cal_message_seq() == seq + 1);
  CHECK(std::string(r.app.cal_message()).find("punto 1: la placa mide") == 0);
  set_ma(20.0f);
  r.run(200);
  CHECK(r.app.cal_next(why, sizeof why));
  r.run(400);
  CHECK(!r.app.calibrating() && std::string(r.app.cal_message()).find("calibracion de mA guardada") == 0);
  set_ma(12.0f);
  r.run(200);
  hart::LoopMeasurement m;
  CHECK(r.app.meas().get(m) && std::fabs(m.loop_ma - 12.0f) < 0.01f);
  CHECK(r.app.cal_begin(false, 21.0f, 16.0f, why, sizeof why) && r.app.cal_cancel() && !r.app.calibrating());
  CHECK(std::string(r.app.cal_message()) == "calibracion cancelada: cancelada por el usuario");
  CHECK(r.app.cal_factory() && r.app.meas().cal().ma_gain == 1.0f);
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
  for (const char* p = "meas\r\n"; *p; p++) r.app.commands().feed(*p);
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
  test_settings_s4();
  test_cal_methods();
  test_cli();
  std::printf("\nRESULTADO (app): %d verificaciones OK, %d fallas\n", g_ok, g_fail);
  return g_fail == 0 ? 0 : 1;
}

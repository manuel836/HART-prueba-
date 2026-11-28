// app.cpp — ver app.h
#include "app.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "settings.h"
#include "write_service.h"

namespace app {

AppConfig default_app_config() {
  AppConfig c;
  c.loop.live_v = LOOP_LIVE_V;
  c.loop.overcurrent_ma = LOOP_OVERCURRENT_MA;
  c.loop.min_terminal_v = LOOP_MIN_TERMINAL_V;
  c.meas.fsr_ma_v = MEAS_FSR_MA_V;
  c.meas.fsr_v_v = MEAS_FSR_V_V;
  c.cal.shunt_ohm = MEAS_SHUNT_OHM;
  c.cal.divider = MEAS_DIVIDER;
  c.auto_off_ms = (uint32_t)LOOP_AUTO_OFF_MIN * 60u * 1000u;
  return c;
}

App::App(hal::BoardIO& board, hal::MeasIO& meas_io, hal::Clock& clock, hal::KvStore& kv,
         hal::Console& con, const AppConfig& cfg)
    : board_(board), clock_(clock), kv_(kv), con_(con), cfg_(cfg),
      meas_(meas_io, cfg.meas), lpio_(board, meas_), loop_(lpio_, cfg.loop),
      wsw_(cfg.debounce_ms), cli_(con) {}

void App::begin() {
  lpio_.set_relay(false);            // LO PRIMERO: K1 en reposo, sin 24 V en bornes
  board_.set_led(false);
  hart::MeasCal c = cfg_.cal;
  bool saved = load_meas_cal(kv_, c);
  meas_.set_cal(c);
  int nset = settings_load(kv_, settings_);
  apply_settings_();
  uint32_t now = clock_.now_ms();
  t_poll_ = now;
  t_activity_ = now;
  if (!begun_) {
    begun_ = true;
    cli_.add("meas", "meas [crudo]", "mA del lazo, V en bornes, modo y DIP ESCRITURA", cmd_meas_, this);
    cli_.add("power", "power on|off", "ALIMENTAR (24 V por K1, con enclavamientos) o LAZO (K1 abierto)", cmd_power_, this);
    cli_.add("cal", "cal ma|v <ref1> <ref2>", "calibracion de 2 puntos contra un patron (punto 1 ahora)", cmd_cal_, this);
    cli_.add("cal", "cal sig | cal cancel", "toma el punto 2 | cancela la calibracion en curso", nullptr, nullptr);
    cli_.add("cal", "cal | cal borrar", "muestra la calibracion | vuelve a la de fabrica", nullptr, nullptr);
    cli_.add("set", "set [clave valor]", "ajustes: tx_amp, dac_centro, cd_on, cd_off, maestro, wifi_ssid, wifi_clave",
             cmd_set_, this);
    cli_.add("set", "set cd <on> <off>", "los dos umbrales de portadora juntos (cuentas del ADC)", nullptr, nullptr);
    cli_.add("set", "set fabrica", "vuelve a los ajustes de fabrica (no toca la calibracion)", nullptr, nullptr);
  }
  if (hart_svc_ && !hart_cmds_) { hart_svc_->register_commands(cli_); hart_cmds_ = true; }
  if (modem_ && !modem_cmds_) { modem_->register_commands(cli_); modem_cmds_ = true; }
  if (writer_ && !writer_cmds_) { writer_->register_commands(cli_); writer_cmds_ = true; }
  con_.printf("[placa] modo LAZO (K1 abierto). Calibracion de mA/V: %s. Escribe 'help'.\n",
              saved ? "guardada" : "de fabrica");
  if (nset > 0)
    con_.printf("[placa] ajustes guardados: tx_amp %u, dac_centro %u, cd_on %u, cd_off %u, maestro %s, WiFi '%s'\n",
                settings_.tx_amp, settings_.dac_center, settings_.cd_on, settings_.cd_off,
                settings_.primary ? "primario" : "secundario", settings_.wifi_ssid);
}

// ------------------------------------------------------------------- ajustes
void App::apply_settings_() {
  if (modem_) modem_->apply_modem(settings_.dac_center, settings_.tx_amp, settings_.cd_on, settings_.cd_off);
  primary_pending_ = hart_master_ != nullptr && hart_master_->primary() != settings_.primary &&
                     !hart_master_->set_primary(settings_.primary);
}

bool App::update_settings(const Settings& s, bool& saved, char* why, size_t n) {
  saved = false;
  if (!settings_check(s, why, n)) return false;
  settings_ = s;
  saved = settings_save(kv_, settings_);
  apply_settings_();
  note_activity();
  return true;
}

bool App::factory_settings() {
  settings_ = Settings();
  bool ok = settings_erase(kv_);
  apply_settings_();
  note_activity();
  return ok;
}

void App::attach_hart(HartMaster& master, HartService& service) {
  hart_master_ = &master;
  hart_svc_ = &service;
  apply_settings_();
  service.set_loop_context(&meas_, &loop_);
  service.set_activity_callback(on_hart_activity_, this);
  if (begun_ && !hart_cmds_) { service.register_commands(cli_); hart_cmds_ = true; }
}

void App::attach_writer(WriteService& writer) {
  writer_ = &writer;
  if (begun_ && !writer_cmds_) { writer.register_commands(cli_); writer_cmds_ = true; }
}

void App::attach_modem(ModemTools& tools) {
  modem_ = &tools;
  apply_settings_();
  tools.set_loop_context(&meas_, &loop_);
  tools.set_activity_callback(on_hart_activity_, this);
  if (begun_ && !modem_cmds_) { tools.register_commands(cli_); modem_cmds_ = true; }
}

void App::report_(hart::LoopEvent ev) {
  if (ev == hart::LoopEvent::NONE) return;
  last_ev_.ev = ev;
  last_ev_.t = clock_.now_ms();
  last_ev_.seq++;
  con_.printf("[lazo] %s\n", hart::loop_event_text(ev));
}

App::ModeReply App::request_mode(bool power) {
  note_activity();
  ModeReply r;
  if (power) {
    if (loop_.powered()) { r.accepted = true; r.already = true; return r; }
    r.ev = loop_.request_power(clock_.now_ms());
    r.accepted = r.ev == hart::LoopEvent::NONE;
    report_(r.ev);                         // si se negó, el porqué queda como último evento
    return r;
  }
  r.accepted = true;
  if (!loop_.powered()) {
    loop_.request_parallel();              // asegura GPIO19 en bajo
    r.already = true;
    return r;
  }
  r.ev = loop_.request_parallel();
  report_(r.ev);
  return r;
}

uint32_t App::auto_off_remaining_ms() const {
  if (!loop_.powered() || !cfg_.auto_off_ms) return 0;
  uint32_t used = clock_.now_ms() - t_activity_;
  return used >= cfg_.auto_off_ms ? 0 : cfg_.auto_off_ms - used;
}

void App::tick() {
  uint32_t now = clock_.now_ms();
  int c;
  while ((c = con_.read_char()) >= 0) cli_.feed((char)c);

  meas_.tick(now);
  if (wsw_.update(board_.write_enable_level(), now)) {
    con_.printf("[placa] interruptor ESCRITURA en %s\n",
                wsw_.on() ? "ON (cada escritura HART sigue pidiendo confirmacion)"
                          : "OFF (no sale ninguna escritura HART)");
  }
  cal_tick_(now);
  if (hart_master_) {
    if (primary_pending_ && hart_master_->set_primary(settings_.primary)) primary_pending_ = false;
    hart_master_->tick(now);
    hart_svc_->tick(now);
    if (writer_) writer_->tick(now);
    if (modem_) modem_->tick(now);
    board_.set_led(hart_master_->carrier());   // LED azul = portadora en el lazo
  }

  if ((uint32_t)(now - t_poll_) >= cfg_.poll_ms) {
    t_poll_ = now;
    report_(loop_.poll(now));
    if (loop_.powered() && cfg_.auto_off_ms && (uint32_t)(now - t_activity_) >= cfg_.auto_off_ms) {
      con_.printf("[lazo] apagado automatico: %u min sin uso (ahorro de bateria)\n",
                  (unsigned)(cfg_.auto_off_ms / 60000u));
      report_(loop_.request_parallel());
    }
  }
}

// ------------------------------------------------------------------ comandos
void App::cmd_meas_(void* ctx, int argc, char** argv) {
  App& a = *static_cast<App*>(ctx);
  a.note_activity();
  hart::LoopMeasurement m;
  const char* modo = a.loop_.powered() ? "ALIMENTAR (K1 cerrado)" : "LAZO (K1 abierto)";
  const char* esc = a.wsw_.on() ? "ON" : "OFF";
  if (a.meas_.get(m)) {
    a.con_.printf("I=%.3f mA  V=%.2f V  modo=%s  ESCRITURA=%s\n", m.loop_ma, m.terminal_v, modo, esc);
  } else {
    a.con_.printf("sin medicion: el ADS1115 no responde  modo=%s  ESCRITURA=%s\n", modo, esc);
  }
  if (argc >= 2 && str_eq(argv[1], "crudo")) {
    a.con_.printf("crudo: shunt %d cuentas (%.4f mA sin cal)  bornes AIN2-AIN3 %d cuentas (%.3f V sin cal)  "
                  "fallas del ADS1115: %u\n",
                  a.meas_.last_counts(hal::MeasChannel::SHUNT), a.meas_.raw_ma(),
                  a.meas_.last_counts(hal::MeasChannel::TERMINAL), a.meas_.raw_v(), (unsigned)a.meas_.failures());
  }
}

void App::cmd_power_(void* ctx, int argc, char** argv) {
  App& a = *static_cast<App*>(ctx);
  a.note_activity();
  if (argc < 2) {
    a.con_.printf("modo %s\n", a.loop_.powered() ? "ALIMENTAR (K1 cerrado)" : "LAZO (K1 abierto)");
    return;
  }
  if (str_eq(argv[1], "on")) {
    ModeReply r = a.request_mode(true);
    if (r.already) { a.con_.write("ya esta en modo ALIMENTAR (K1 cerrado)\n"); return; }
    if (!r.accepted) return;               // se nego: K1 sigue abierto (el porque ya se imprimio)
    a.con_.printf("GPIO19 en alto (K1 cierra si ARMAR 24V esta en ON); verificando el lazo en %u ms...\n",
                  (unsigned)a.cfg_.loop.settle_ms);
  } else if (str_eq(argv[1], "off")) {
    if (a.request_mode(false).already) a.con_.write("ya esta en modo LAZO (K1 abierto)\n");
  } else {
    a.con_.write("uso: power on|off\n");
  }
}

void App::cmd_cal_(void* ctx, int argc, char** argv) {
  App& a = *static_cast<App*>(ctx);
  a.note_activity();
  const hart::MeasCal& k = a.meas_.cal();
  char why[220];
  if (argc < 2) {
    a.con_.printf("cal mA: ganancia %.5f  offset %+.4f mA | cal V: ganancia %.5f  offset %+.3f V\n",
                  k.ma_gain, k.ma_offset, k.v_gain, k.v_offset);
    if (a.calibrating()) a.con_.printf("calibracion de %s en curso\n", a.unit_());
    return;
  }
  const char* sub = argv[1];
  if (str_eq(sub, "ma") || str_eq(sub, "v")) {
    bool ma = str_eq(sub, "ma");
    float r1 = 0, r2 = 0;
    if (!a.calibrating() && (argc < 4 || !parse_float(argv[2], r1) || !parse_float(argv[3], r2))) {
      a.con_.printf("uso: cal %s <ref1> <ref2>  (lecturas del patron; p. ej. %s)\n", sub,
                    ma ? "cal ma 4.000 20.000" : "cal v 21.30 15.90");
      return;
    }
    if (!a.cal_begin(ma, r1, r2, why, sizeof why)) { a.con_.printf("%s\n", why); return; }
    a.con_.printf("[cal] midiendo el punto 1 (patron %.3f %s)...\n", r1, ma ? "mA" : "V");
  } else if (str_eq(sub, "sig")) {
    if (!a.cal_next(why, sizeof why)) { a.con_.printf("%s\n", why); return; }
    a.con_.printf("[cal] midiendo el punto 2 (patron %.3f %s)...\n", a.cal_.ref2, a.unit_());
  } else if (str_eq(sub, "cancel")) {
    if (!a.cal_cancel()) a.con_.write("no hay calibracion en curso\n");
  } else if (str_eq(sub, "borrar")) {
    bool saved = a.cal_factory();
    a.con_.printf("calibracion de fabrica (ganancia 1, offset 0) %s\n", saved ? "guardada" : "aplicada (no se pudo guardar)");
  } else {
    a.con_.write("uso: cal ma|v <ref1> <ref2> | cal sig | cal cancel | cal borrar | cal\n");
  }
}

void App::cmd_set_(void* ctx, int argc, char** argv) {
  App& a = *static_cast<App*>(ctx);
  a.note_activity();
  if (argc < 2) { a.print_settings_(); return; }
  if (argc == 2 && str_eq(argv[1], "fabrica")) {
    bool ok = a.factory_settings();
    a.con_.printf("[ajustes] valores de fabrica %s (la calibracion de mA/V no cambia; para eso 'cal borrar')\n",
                  ok ? "restaurados" : "aplicados (AVISO: no se pudieron borrar los guardados)");
    return;
  }
  if (argc < 3) { a.con_.write("uso: set | set <clave> <valor> | set fabrica   (escribe 'set' para ver las claves)\n"); return; }
  // el valor puede llevar espacios (nombre del WiFi): se juntan los argumentos
  char val[96];
  size_t k = 0;
  for (int i = 2; i < argc; i++) {
    for (const char* p = argv[i]; *p && k + 2 < sizeof val; p++) val[k++] = *p;
    if (i + 1 < argc && k + 2 < sizeof val) val[k++] = ' ';
  }
  val[k] = '\0';
  Settings s = a.settings_;
  char why[200];
  bool saved = false;
  if (!settings_set(s, argv[1], val, why, sizeof why) || !a.update_settings(s, saved, why, sizeof why)) {
    a.con_.printf("[ajustes] %s\n", why);
    return;
  }
  const char* fin = saved ? "guardado" : "aplicado (AVISO: no se pudo guardar; se pierde al reiniciar)";
  if (str_eq(argv[1], "wifi_clave")) {
    a.con_.printf("[ajustes] wifi_clave cambiada (%u caracteres): %s; se aplica al reiniciar la placa\n",
                  (unsigned)strlen(s.wifi_pass), saved ? "guardada" : "NO se pudo guardar");
  } else if (str_eq(argv[1], "wifi_ssid")) {
    a.con_.printf("[ajustes] wifi_ssid = '%s': %s; se aplica al reiniciar la placa\n", s.wifi_ssid, fin);
  } else if (str_eq(argv[1], "maestro")) {
    a.con_.printf("[ajustes] maestro = %s: %s\n", s.primary ? "primario" : "secundario", fin);
    if (s.primary)
      a.con_.write("[ajustes] AVISO: como maestro PRIMARIO la placa compite con el DCS/PLC por el lazo; usalo solo "
                   "en banco o si no hay otro maestro primario conectado\n");
  } else {
    a.con_.printf("[ajustes] %s = %s: %s", argv[1], val, fin);
    if (str_eq(argv[1], "tx_amp")) a.con_.printf(" (~%.0f mVpp sobre 250 ohm)", s.tx_amp * SET_TX_MVPP_PER_COUNT);
    if (str_eq(argv[1], "cd_on") || str_eq(argv[1], "cd_off"))
      a.con_.printf(" (~%.0f mVpp en el lazo)", (str_eq(argv[1], "cd_on") ? s.cd_on : s.cd_off) / 1.65f);
    if (str_eq(argv[1], "cd")) a.con_.printf(" (ON ~%.0f / OFF ~%.0f mVpp en el lazo)", s.cd_on / 1.65f, s.cd_off / 1.65f);
    a.con_.write("\n");
  }
}

void App::print_settings_() {
  const Settings& s = settings_;
  con_.printf("[ajustes] tx_amp     %3u  (%d..%d cuentas del DAC; ~%.0f mVpp sobre 250 ohm)\n", s.tx_amp, SET_TX_AMP_MIN,
              SET_TX_AMP_MAX, s.tx_amp * SET_TX_MVPP_PER_COUNT);
  con_.printf("[ajustes] dac_centro %3u  (%d..%d; reposo del DAC ~ VREF 1.32 V)\n", s.dac_center, SET_DAC_CENTER_MIN,
              SET_DAC_CENTER_MAX);
  con_.printf("[ajustes] cd_on      %3u  (%d..%d cuentas; ~%.0f mVpp en el lazo)\n", s.cd_on, SET_CD_ON_MIN,
              SET_CD_ON_MAX, s.cd_on / 1.65f);
  con_.printf("[ajustes] cd_off     %3u  (%d..cd_on-%d; ~%.0f mVpp)\n", s.cd_off, SET_CD_OFF_MIN, SET_CD_GAP,
              s.cd_off / 1.65f);
  con_.printf("[ajustes] maestro    %s  (secundario | primario)%s\n", s.primary ? "primario" : "secundario",
              primary_pending_ ? " (se aplica cuando termine la operacion en curso)" : "");
  con_.printf("[ajustes] wifi_ssid  '%s'\n", s.wifi_ssid);
  con_.printf("[ajustes] wifi_clave %s\n", s.default_pass() ? "DE FABRICA: cambiala con 'set wifi_clave <clave>'"
                                                             : "configurada (no se muestra)");
}

// --------------------------------------------------- calibración de 2 puntos
void App::cal_note_(const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(cal_msg_, sizeof cal_msg_, fmt, ap);
  va_end(ap);
  cal_msg_seq_++;
  con_.printf("[cal] %s\n", cal_msg_);
}

App::CalView App::cal_view() const {
  CalView v;
  v.kind = cal_.kind;
  v.step = cal_.step;
  v.ref1 = cal_.ref1;
  v.ref2 = cal_.ref2;
  v.raw1 = cal_.raw1;
  v.n = cal_.n;
  v.need = cfg_.cal_samples;
  return v;
}

bool App::cal_begin(bool ma, float r1, float r2, char* why, size_t n) {
  note_activity();
  const char* u = ma ? "mA" : "V";
  if (calibrating()) {
    snprintf(why, n, "ya hay una calibracion en curso: termina con 'cal sig' o 'cal cancel'");
    return false;
  }
  float hi = ma ? 25.0f : 40.0f, span = ma ? 4.0f : 2.0f;
  if (!isfinite(r1) || !isfinite(r2) || r1 < 0 || r1 > hi || r2 < 0 || r2 > hi) {
    snprintf(why, n, "los valores del patron deben estar entre 0 y %.0f %s", hi, u);
    return false;
  }
  if (fabsf(r2 - r1) < span) {
    snprintf(why, n, "los dos puntos deben estar separados al menos %.0f %s (p. ej. %s)", span, u,
             ma ? "4 y 20 mA" : "los voltajes a 4 y a 20 mA");
    return false;
  }
  if (!meas_.ok()) { snprintf(why, n, "sin medicion (ADS1115): no se puede calibrar"); return false; }
  cal_ = CalRun();
  cal_.kind = ma ? CalKind::CURRENT : CalKind::VOLTAGE;
  cal_.ref1 = r1;
  cal_.ref2 = r2;
  cal_start_capture_(clock_.now_ms());
  return true;
}

bool App::cal_next(char* why, size_t n) {
  note_activity();
  if (!calibrating()) {
    snprintf(why, n, "no hay calibracion en curso: empieza con 'cal ma <ref1> <ref2>' o 'cal v <ref1> <ref2>'");
    return false;
  }
  if (cal_.step != CalStep::WAIT_USER) { snprintf(why, n, "espera: se esta midiendo un punto"); return false; }
  cal_.step = CalStep::CAPTURE_2;
  cal_start_capture_(clock_.now_ms());
  return true;
}

bool App::cal_cancel() {
  note_activity();
  if (!calibrating()) return false;
  cal_abort_("cancelada por el usuario");
  return true;
}

bool App::cal_factory() {
  note_activity();
  if (calibrating()) cal_abort_("se borro la calibracion");
  hart::MeasCal c = meas_.cal();
  c.ma_gain = 1.0f; c.ma_offset = 0.0f; c.v_gain = 1.0f; c.v_offset = 0.0f;
  meas_.set_cal(c);
  return save_meas_cal(kv_, c);
}

void App::cal_start_capture_(uint32_t now) {
  hal::MeasChannel ch = cal_.kind == CalKind::CURRENT ? hal::MeasChannel::SHUNT : hal::MeasChannel::TERMINAL;
  cal_.acc = 0;
  cal_.n = 0;
  cal_.seq = meas_.seq(ch);
  cal_.t = now;
}

void App::cal_abort_(const char* why) {
  cal_note_("calibracion cancelada: %s", why);
  cal_ = CalRun();
}

void App::cal_tick_(uint32_t now) {
  if (cal_.kind == CalKind::NO_CAL) return;
  if (cal_.step == CalStep::WAIT_USER) {
    if ((uint32_t)(now - cal_.t) >= cfg_.cal_wait_ms) cal_abort_("paso demasiado tiempo sin 'cal sig'");
    return;
  }
  if (!meas_.ok()) { cal_abort_("se perdio la medicion (ADS1115)"); return; }
  hal::MeasChannel ch = cal_.kind == CalKind::CURRENT ? hal::MeasChannel::SHUNT : hal::MeasChannel::TERMINAL;
  uint32_t s = meas_.seq(ch);
  if (s != cal_.seq) {
    cal_.seq = s;
    cal_.acc += meas_.last_raw(ch);
    cal_.n++;
  }
  if (cal_.n < cfg_.cal_samples) {
    if ((uint32_t)(now - cal_.t) > 5000u) cal_abort_("el ADS1115 dejo de entregar lecturas");
    return;
  }
  float raw = (float)(cal_.acc / cal_.n);
  if (cal_.step == CalStep::CAPTURE_1) {
    if (cal_.kind == CalKind::CURRENT && raw < 0.5f) {
      cal_abort_("no circula corriente por el shunt: usa el modo ALIMENTAR (o 4 HILOS con JP2) con el patron en serie");
      return;
    }
    cal_.raw1 = raw;
    cal_.step = CalStep::WAIT_USER;
    cal_.t = now;
    cal_note_("punto 1: la placa mide %.4f %s sin calibrar (patron %.3f %s). "
              "Lleva el lazo a %.3f %s y escribe 'cal sig' (en la pagina: MEDIR PUNTO 2); para cancelar, 'cal cancel'",
              raw, unit_(), cal_.ref1, unit_(), cal_.ref2, unit_());
    return;
  }
  cal_finish_(raw);
}

void App::cal_finish_(float raw2) {
  const char* u = unit_();
  char msg[200];
  con_.printf("[cal] punto 2: la placa mide %.4f %s sin calibrar (patron %.3f %s)\n", raw2, u, cal_.ref2, u);
  if (fabsf(raw2 - cal_.raw1) < 1.0f) {
    snprintf(msg, sizeof msg, "los dos puntos dieron casi la misma lectura (%.3f y %.3f %s): cambiaste el lazo al punto 2?",
             cal_.raw1, raw2, u);
    cal_abort_(msg);
    return;
  }
  float g = 1.0f, o = 0.0f;
  if (!hart::two_point_cal(cal_.raw1, cal_.ref1, raw2, cal_.ref2, g, o)) {
    snprintf(msg, sizeof msg, "la ganancia salio %.4f (fuera de 0.5-1.5): revisa la conexion del patron y los valores tecleados; no se guardo", g);
    cal_abort_(msg);
    return;
  }
  hart::MeasCal c = meas_.cal();
  if (cal_.kind == CalKind::CURRENT) { c.ma_gain = g; c.ma_offset = o; }
  else { c.v_gain = g; c.v_offset = o; }
  meas_.set_cal(c);
  bool saved = save_meas_cal(kv_, c);
  cal_note_("calibracion de %s %s: ganancia %.5f, offset %+.4f %s", u,
            saved ? "guardada" : "aplicada (AVISO: no se pudo guardar; se pierde al reiniciar)", g, o, u);
  cal_ = CalRun();
}

}  // namespace app

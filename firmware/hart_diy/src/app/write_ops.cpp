// write_ops.cpp — S5b de WriteService (ver write_service.h):
//   * corriente fija (cmd 40) con hart::FixedCurrentWatchdog y su salida automática;
//   * prueba de lazo y ajuste 4-20 mA: hart::run_loop_check() / hart::run_current_trim() TAL
//     CUAL, en el hal::Worker a pasos, con cada petición por check_write();
//   * modo experto: dirección de sondeo (cmd 6), reset (cmd 42) y comandos crudos.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app.h"
#include "write_service.h"

namespace app {

static bool parse_f(const char* s, float& out) { return parse_float(s, out) && isfinite(out); }

static const char* op_tag(WriteField f) { return f == WriteField::CURRENT_TRIM ? "ajuste" : "prueba"; }

WriteService::~WriteService() {
  // El firmware se destruye a mitad de una prueba o de un ajuste (la placa virtual cambia de
  // escenario): el trabajador termina sin mandar nada más. En el ESP32 real un reinicio deja
  // al transmisor como esté; por eso la ayuda y la página insisten en 'salir'.
  if (worker_ && worker_->running()) {
    op_kill_ = op_abort_req_ = true;
    for (int i = 0; i < 1000 && worker_->running(); i++) worker_->resume();
  }
}

bool WriteService::is_exit_req_(const hart::WriteRequest& q) {
  return q.cmd == hart::CMD_FIXED_CURRENT && q.len == 4 && hart::be_float(q.data) == 0.0f;
}

MeasSource WriteService::resolve_meas_(MeasSource s) const {
  if (s != MeasSource::AUTO) return s;
  // La corriente pasa por el shunt de la placa en ALIMENTAR y en 4 HILOS (JP2); en LAZO
  // (paralelo con el lazo del DCS) no: ahí manda el multímetro del técnico.
  const hart::LoopMeasurement& m = app_.loop().last();
  if (app_.loop().powered() || (m.ok && m.loop_ma > 3.0f)) return MeasSource::BOARD;
  return MeasSource::METER;
}

// ------------------------------------------------------------- armado (S5b)
bool WriteService::build_output_(const DeviceInfo& d, WriteField f, const char* v, Pending& p, char* why, size_t n) {
  hart::WriteRequest& q = p.req;
  if (fixed_.active && fixed_.poll == d.poll)
    snprintf(p.before, sizeof p.before, "corriente fija %.3f mA", fixed_.ma);
  else if (d.has2)
    snprintf(p.before, sizeof p.before, "salida normal (sigue a la PV): %.3f mA, %.1f %%", d.c2.current_ma, d.c2.percent);
  else
    snprintf(p.before, sizeof p.before, "salida normal (sigue a la PV)");
  bool board = p.opt.meas == MeasSource::BOARD;
  const char* src = board ? "la placa" : "tu multimetro ('medido <mA>')";
  if (f != WriteField::FIXED_CURRENT && board) {
    hart::LoopMeasurement m;
    if (!app_.meas().get(m)) { snprintf(why, n, "sin medicion de la placa (ADS1115): usa 'multimetro'"); return false; }
  }
  const hart::MeasCal& cal = app_.meas().cal();
  bool uncal = cal.ma_gain == 1.0f && cal.ma_offset == 0.0f;
  switch (f) {
    case WriteField::FIXED_CURRENT: {
      float ma = 0;
      if (!parse_f(v, ma) || !hart::req_fixed_current(ma, q)) {
        snprintf(why, n, "la corriente fija va de 3.5 a 23.0 mA; 0 = salir de corriente fija");
        return false;
      }
      // 0 mA: salir por el camino normal (sirve para un equipo que ya estaba fijo, p. ej.
      // después de un reinicio de la placa; el bit 0x08 del estado lo delata)
      if (ma == 0.0f)
        snprintf(p.after, sizeof p.after, "salida normal: sale de corriente fija (cmd 40 con 0 mA)");
      else
        snprintf(p.after, sizeof p.after, "corriente fija %.3f mA (el DCS vera %.1f %%)", ma, (ma - 4.0f) / 16.0f * 100.0f);
      return true;
    }
    case WriteField::LOOP_TEST: {
      char buf[96];
      snprintf(buf, sizeof buf, "%s", v);
      p.npoints = 0;
      p.hold_ms = 5000;
      char* save = nullptr;
      for (char* t = strtok_r(buf, " ,;", &save); t; t = strtok_r(nullptr, " ,;", &save)) {
        if (str_eq(t, "espera")) {
          char* s2 = strtok_r(nullptr, " ,;", &save);
          float sec = 0;
          if (!s2 || !parse_f(s2, sec) || sec < 1.0f || sec > 120.0f) {
            snprintf(why, n, "la espera en cada punto va de 1 a 120 s (p. ej. prueba_lazo 4 12 20 espera 10)");
            return false;
          }
          p.hold_ms = (uint32_t)(sec * 1000.0f);
          continue;
        }
        float x = 0;
        hart::WriteRequest tmp;
        if (!parse_f(t, x) || x == 0.0f || !hart::req_fixed_current(x, tmp)) {
          snprintf(why, n, "cada punto va de 3.5 a 23.0 mA (p. ej. prueba_lazo 4 12 20 espera 10)");
          return false;
        }
        if (p.npoints >= MAX_POINTS) { snprintf(why, n, "la prueba de lazo es de hasta %u puntos", MAX_POINTS); return false; }
        p.points[p.npoints++] = x;
      }
      if (!p.npoints) {
        static const float DEF[] = {4.0f, 8.0f, 12.0f, 16.0f, 20.0f};
        for (float x : DEF) p.points[p.npoints++] = x;
      }
      hart::req_fixed_current(p.points[0], q);
      char list[64];
      size_t k = 0;
      for (uint8_t i = 0; i < p.npoints && k + 10 < sizeof list; i++)
        k += (size_t)snprintf(list + k, sizeof list - k, i ? " -> %g" : "%g", p.points[i]);
      snprintf(p.after, sizeof p.after, "prueba de lazo %s mA, %lu s en cada punto, medida con %s%s; al final vuelve a "
               "la salida normal", list, (unsigned long)(p.hold_ms / 1000u), src,
               board && uncal ? " (SIN CALIBRAR)" : "");
      return true;
    }
    case WriteField::CURRENT_TRIM:
      hart::req_fixed_current(4.0f, q);
      snprintf(p.before, sizeof p.before, "cero y ganancia de la salida como estan");
      snprintf(p.after, sizeof p.after, "ajuste 4-20 mA: fija 4 y 20 mA y corrige (cmd 45/46) con lo que mide %s%s, "
               "tolerancia 0.002 mA; al final vuelve a la salida normal", src,
               board && uncal ? " (SIN CALIBRAR: corre 'cal ma' antes)" : "");
      return true;
    default:
      break;
  }
  snprintf(why, n, "campo no soportado");
  return false;
}

// El campo que arma cada comando conocido (para no mandarlo "crudo")
static const char* field_for_cmd(uint8_t c) {
  switch (c) {
    case 6: return "direccion";
    case 17: return "mensaje";
    case 18: return "tag, descriptor o fecha";
    case 19: return "ensamble";
    case 22: return "tag_largo";
    case 34: return "amortiguamiento";
    case 35: return "rango";
    case 36: return "urv_actual";
    case 37: return "lrv_actual";
    case 40: return "corriente o prueba_lazo (siempre con el vigilante de corriente fija)";
    case 42: return "reset";
    case 43: return "cero";
    case 44: return "unidades";
    case 45: case 46: return "ajuste_ma";
    case 47: return "funcion";
  }
  return nullptr;
}

static int hexval(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

bool WriteService::build_expert_(const DeviceInfo& d, WriteField f, const char* v, Pending& p, char* why, size_t n) {
  hart::WriteRequest& q = p.req;
  switch (f) {
    case WriteField::POLL_ADDRESS: {
      char* end = nullptr;
      unsigned long a = strtoul(v, &end, 10);
      if (!*v || *end || a > 63) { snprintf(why, n, "la direccion de sondeo va de 0 a 63"); return false; }
      if (a == d.poll) { snprintf(why, n, "el equipo ya esta en la direccion %lu", a); return false; }
      if (cache_.get((uint8_t)a)) { snprintf(why, n, "ya hay un equipo conocido en la direccion %lu: elige otra", a); return false; }
      bool loop_on = a == 0;   // 0: salida 4-20 mA activa; otra: multidrop (salida fija en 4 mA)
      if (!hart::req_write_polling_address((uint8_t)a, d.c0.hart_revision, loop_on, q)) {
        snprintf(why, n, "datos invalidos para el cmd 6");
        return false;
      }
      snprintf(p.before, sizeof p.before, "direccion de sondeo %u (%s)", d.poll,
               d.poll == 0 ? "salida 4-20 mA activa" : "multidrop");
      snprintf(p.after, sizeof p.after, "direccion de sondeo %lu (%s)", a,
               loop_on ? "salida 4-20 mA activa" : "multidrop: salida fija en 4 mA, el DCS deja de ver la medicion");
      return true;
    }
    case WriteField::DEVICE_RESET:
      hart::req_no_data(hart::CMD_DEVICE_RESET, q);
      snprintf(p.before, sizeof p.before, "el equipo funcionando");
      snprintf(p.after, sizeof p.after, "reinicio del equipo (cmd 42): deja de medir unos segundos y la salida puede "
               "irse a su valor de falla");
      return true;
    case WriteField::RAW: {
      // "<cmd> [datos en hexadecimal, con o sin espacios]"
      char* end = nullptr;
      unsigned long c = strtoul(v, &end, 0);
      if (end == v || c > 255 || (*end && *end != ' ')) {
        snprintf(why, n, "crudo va como: <cmd 0..255> [datos en hex] (p. ej. crudo 130 01 0A FF)");
        return false;
      }
      if (hart::is_read_command((uint8_t)c)) {
        snprintf(why, n, "el cmd %lu es una lectura: no se manda como escritura", c);
        return false;
      }
      const char* fld = field_for_cmd((uint8_t)c);
      if (fld) { snprintf(why, n, "el cmd %lu lo arma el firmware: usa el campo '%s'", c, fld); return false; }
      if (hart::is_known_write_command((uint8_t)c)) {
        snprintf(why, n, "el cmd %lu no esta disponible en esta version", c);
        return false;
      }
      uint8_t len = 0;
      int hi = -1;
      for (const char* s = end; *s; s++) {
        if (*s == ' ') continue;
        int h = hexval(*s);
        if (h < 0) { snprintf(why, n, "los datos van en hexadecimal (0-9, A-F)"); return false; }
        if (hi < 0) { hi = h; continue; }
        if (len >= sizeof q.data) { snprintf(why, n, "hasta %u bytes de datos", (unsigned)sizeof q.data); return false; }
        q.data[len++] = (uint8_t)(hi * 16 + h);
        hi = -1;
      }
      if (hi >= 0) { snprintf(why, n, "los datos en hex van de 2 en 2 (falta un digito)"); return false; }
      q.cmd = (uint8_t)c;
      q.len = len;
      q.echo_expected = false;   // no sabemos qué responde
      char hex[100] = "(sin datos)";
      size_t k = 0;
      for (uint8_t i = 0; i < len && k + 4 < sizeof hex; i++)
        k += (size_t)snprintf(hex + k, sizeof hex - k, i ? " %02X" : "%02X", q.data[i]);
      snprintf(p.before, sizeof p.before, "lo que tenga el equipo (el firmware no sabe que hace el cmd %lu)", c);
      snprintf(p.after, sizeof p.after, "cmd %lu con %u bytes: %s", c, len, hex);
      return true;
    }
    default:
      break;
  }
  snprintf(why, n, "campo no soportado");
  return false;
}

// ------------------------------------------------- efectos de una escritura
void WriteService::after_write_(uint32_t now) {
  if (res_.field == WriteField::FIXED_CURRENT && is_exit_req_(out_)) {
    bool accepted = res_.answered && res_.cls == hart::RcClass::OK;
    if (accepted && fixed_.active && fixed_.poll == res_.poll) fixed_exited_("corriente 0");
  } else if (res_.field == WriteField::FIXED_CURRENT) {
    bool accepted = res_.answered && (res_.cls == hart::RcClass::OK || res_.cls == hart::RcClass::WARNING);
    if (accepted || !res_.answered) {
      // sin respuesta no se sabe si entró: por si acaso se trata como fija y se sale
      float ma = accepted && m_.response().payload_len() >= 4 ? hart::be_float(m_.response().payload())
                                                               : hart::be_float(out_.data);
      const DeviceInfo* d = cache_.get(res_.poll);
      if (d) fixed_entered_(res_.poll, d->long_addr, d->c0.device_id, res_.tag, ma, out_ctx_, pend_.opt.web, now);
      if (!res_.answered) request_exit("no se supo si el equipo quedo en corriente fija");
    }
  } else if (res_.field == WriteField::DEVICE_RESET && res_.answered && res_.cls == hart::RcClass::OK) {
    if (fixed_.active && fixed_.poll == res_.poll) fixed_exited_("el equipo se reinicio (cmd 42)");
  }
}

// ----------------------------------------------------- corriente fija
void WriteService::fixed_entered_(uint8_t poll, const hart::Address& a, uint32_t dev, const char* tag, float ma,
                                  const hart::GuardContext& c, bool web, uint32_t now) {
  if (!fixed_.active || fixed_.device_id != dev) {
    fixed_ = Fixed();
    fixed_.t0 = now;
  }
  fixed_.active = true;
  fixed_.poll = poll;
  fixed_.addr = a;
  fixed_.device_id = dev;
  snprintf(fixed_.tag, sizeof fixed_.tag, "%s", tag);
  fixed_.ma = ma;
  fixed_.web = web;
  fixed_.ctx = c;          // la autorización de ESTA entrada (con el DIP en ON): sirve solo para salir
  fixed_.powered_by_us = app_.loop().powered();
  wd_.entered(now);
  t_fixed_act_ = now;
  if (web) t_web_ = now;
  exit_sniff_said_ = false;
}

void WriteService::fixed_exited_(const char* how) {
  if (!fixed_.active) return;
  con_.printf("[escritura] dir %u '%s' fuera de corriente fija (%s): la salida vuelve a seguir a la PV\n", fixed_.poll,
              fixed_.tag, how);
  fixed_.active = false;
  wd_.exited();
  exit_reason_[0] = '\0';
  exit_tries_ = 0;
}

uint32_t WriteService::fixed_idle_left_ms() const {
  if (!fixed_.active) return 0;
  uint32_t used = now_ - t_fixed_act_;
  return used >= (uint32_t)HART_FIXED_CURRENT_IDLE_MS ? 0 : (uint32_t)HART_FIXED_CURRENT_IDLE_MS - used;
}

bool WriteService::request_exit(const char* reason) {
  if (state_ == State::OPERATING) { op_abort_(reason); return true; }
  if (!fixed_.active) return false;
  if (exit_reason_[0] == '\0') {
    snprintf(exit_reason_, sizeof exit_reason_, "%s", reason);
    exit_tries_ = 0;
    exit_retry_at_ = now_;
    con_.printf("[escritura] saliendo de corriente fija en dir %u '%s': %s\n", fixed_.poll, fixed_.tag, reason);
  }
  return true;
}

// Las salidas automáticas (las operaciones largas vigilan las suyas en op_tick_)
void WriteService::fixed_watch_(uint32_t now) {
  if (!fixed_.active || state_ == State::OPERATING) return;
  // Se cortó la alimentación que dábamos: el transmisor se apagó y vuelve con su salida normal
  if (fixed_.powered_by_us && !app_.loop().powered()) {
    exit_st_ = ExitSt::NONE;
    fixed_exited_("se corto la alimentacion del lazo: el transmisor se apago");
    return;
  }
  if (exit_reason_[0] != '\0') return;
  char why[80];
  if (wd_.must_exit(now)) {
    snprintf(why, sizeof why, "pasaron %lu min sin usar la corriente fija", (unsigned long)(HART_FIXED_CURRENT_IDLE_MS / 60000u));
    request_exit(why);
  } else if (fixed_.web && web_lost_(now)) {
    request_exit("se perdio la conexion con la pagina");
  }
}

void WriteService::exit_tick_(uint32_t now) {
  switch (exit_st_) {
    case ExitSt::NONE: {
      if (!fixed_.active || exit_reason_[0] == '\0') return;
      if ((int32_t)(now - exit_retry_at_) < 0) return;
      if (m_.listen_only()) {          // la escucha jamás transmite (CLAUDE.md §2.7)
        if (!exit_sniff_said_) {
          exit_sniff_said_ = true;
          con_.printf("[escritura] ATENCION: dir %u '%s' sigue en corriente fija y el modo escucha no deja transmitir: "
                      "apaga la escucha ('sniff off') para que salga\n", fixed_.poll, fixed_.tag);
        }
        return;
      }
      if (!svc_.yield_for_write()) {   // salir de corriente fija tiene prioridad sobre un barrido
        svc_.stop();
        return;
      }
      if (m_.busy()) return;
      m_.clear();
      m_.reserve_(true);
      hart::WriteRequest q;
      hart::req_fixed_current(0.0f, q);
      hart::GuardResult g = hart::check_write(q, fixed_.ctx);   // la autorización de la entrada
      if (g != hart::GuardResult::OK || !m_.request_write_(fixed_.addr, q)) {
        m_.reserve_(false);
        con_.printf("[escritura] no se pudo mandar la salida de corriente fija: %s\n",
                    g != hart::GuardResult::OK ? hart::guard_text(g) : "el maestro no acepto la trama");
        exit_retry_at_ = now + 1000;
        return;
      }
      exit_tries_++;
      exit_st_ = ExitSt::SENDING;
      return;
    }
    case ExitSt::SENDING: {
      if (!m_.done()) return;
      bool ok = m_.result() == HartMaster::Result::OK &&
                hart::classify_rc(hart::CMD_FIXED_CURRENT, m_.response().response_code()) == hart::RcClass::OK;
      m_.clear();
      if (!ok) {
        m_.reserve_(false);
        exit_st_ = ExitSt::NONE;
        if (exit_tries_ < 3) {
          exit_retry_at_ = now + 300;
        } else {
          con_.printf("[escritura] ATENCION: dir %u '%s' no confirma la salida de corriente fija (%u intentos): se "
                      "reintenta cada 10 s; si no responde, apaga el transmisor\n", fixed_.poll, fixed_.tag, exit_tries_);
          exit_tries_ = 0;
          exit_retry_at_ = now + 10000;
        }
        return;
      }
      char why[80];
      snprintf(why, sizeof why, "%s", exit_reason_);
      exit_poll_ = fixed_.poll;
      hart::Address a = fixed_.addr;
      fixed_exited_(why);
      // releer cómo quedó la salida (cmd 2)
      if (cache_.get(exit_poll_) && m_.request_reserved_read_(a, 2)) { exit_st_ = ExitSt::REREAD; return; }
      m_.reserve_(false);
      exit_st_ = ExitSt::NONE;
      return;
    }
    case ExitSt::REREAD: {
      if (!m_.done()) return;
      if (m_.result() == HartMaster::Result::OK && svc_.store_response(exit_poll_, 2, m_.response())) {
        const DeviceInfo* d = cache_.get(exit_poll_);
        if (d && d->has2)
          con_.printf("[escritura] dir %u: el equipo reporta %.3f mA (%.1f %%)\n", exit_poll_, d->c2.current_ma,
                      d->c2.percent);
      }
      m_.clear();
      m_.reserve_(false);
      exit_st_ = ExitSt::NONE;
      return;
    }
  }
}

// ------------------------------------------- operaciones en el trabajador
void WriteService::op_entry_(void* ctx) { static_cast<WriteService*>(ctx)->op_run_(); }

// Corre en el trabajador. pend_ no cambia mientras tanto (prepare() se niega si busy()).
void WriteService::op_run_() {
  if (res_.field == WriteField::CURRENT_TRIM) {
    hart::TrimOptions o;
    res_.trim = hart::run_current_trim(io_, o);
  } else {
    res_.npoints = pend_.npoints;
    // run_loop_check() se detiene en el primer punto que no puede fijar: los que no alcanzó
    // quedan con set_ma < 0 ("no se probo")
    for (uint8_t i = 0; i < pend_.npoints; i++) res_.points[i] = hart::LoopCheckPoint{-1.0f, 0.0f, false};
    hart::run_loop_check(io_, pend_.points, pend_.npoints, res_.points, pend_.hold_ms);
  }
}

bool WriteService::op_transact_(const hart::WriteRequest& q, hart::Frame& r) {
  bool exit = is_exit_req_(q);
  if (op_kill_ || (op_abort_req_ && !exit)) return false;
  if (q.cmd == hart::CMD_FIXED_CURRENT && !exit) op_level_ = hart::be_float(q.data);
  typed_ok_ = false;                    // la salida va a cambiar: la lectura tecleada ya no vale
  op_req_ = q;
  op_tx_sent_ = false;
  op_tx_ok_ = false;
  op_wait_ = OpWait::TX;
  while (op_wait_ == OpWait::TX && !op_kill_) worker_->yield();
  if (op_kill_ || !op_tx_ok_) return false;
  r = op_resp_;
  return true;
}

bool WriteService::op_measure_(float& ma) {
  if (op_kill_ || op_abort_req_) return false;
  if (op_opt_.meas == MeasSource::BOARD) {
    hart::LoopMeasurement m;
    if (!app_.meas().get(m)) return false;
    ma = m.loop_ma;
    return true;
  }
  if (!typed_ok_) {
    snprintf(op_note_, sizeof op_note_, "dir %u en %.3f mA fijos: teclea lo que marca tu multimetro", op_poll_, op_level_);
    con_.printf("[%s] dir %u en %.3f mA fijos: escribe lo que marca tu multimetro con 'medido <mA>'\n",
                op_tag(res_.field), op_poll_, op_level_);
    op_t_user_ = now_;
    op_wait_ = OpWait::USER;
    while (op_wait_ == OpWait::USER && !op_kill_) worker_->yield();
    if (op_kill_ || !typed_ok_) return false;
  }
  ma = typed_ma_;
  return true;
}

void WriteService::op_wait_ms_(uint32_t ms) {
  if (op_kill_ || op_abort_req_) return;  // interrumpida: directo a la salida de corriente fija
  op_until_ = now_ + ms;
  op_wait_ = OpWait::TIME;
  while (op_wait_ == OpWait::TIME && !op_kill_) worker_->yield();
}

void WriteService::op_report_(const char* msg) {
  snprintf(op_note_, sizeof op_note_, "%s", msg);
  con_.printf("[%s] %s\n", op_tag(res_.field), msg);
}

void WriteService::op_abort_(const char* reason) {
  if (state_ != State::OPERATING || op_abort_req_) return;
  op_abort_req_ = true;
  snprintf(op_abort_why_, sizeof op_abort_why_, "%s", reason);
  con_.printf("[escritura] se interrumpe %s: %s; sale de corriente fija\n",
              res_.field == WriteField::CURRENT_TRIM ? "el ajuste" : "la prueba de lazo", reason);
}

bool WriteService::reading(float ma, char* why, size_t n) {
  if (state_ != State::OPERATING || op_wait_ != OpWait::USER) {
    snprintf(why, n, "no estoy esperando una lectura del multimetro");
    return false;
  }
  if (!(ma >= 0.0f && ma <= 30.0f)) { snprintf(why, n, "la lectura va en mA (de 0 a 30)"); return false; }
  typed_ma_ = ma;
  typed_ok_ = true;
  if (fixed_.active) touch_fixed_(now_);
  con_.printf("[%s] lectura del multimetro: %.4f mA\n", op_tag(res_.field), ma);
  return true;
}

WriteService::OpStatus WriteService::op_status() const {
  OpStatus s;
  s.running = state_ == State::OPERATING;
  s.waiting_reading = s.running && op_wait_ == OpWait::USER;
  s.level_ma = op_level_;
  if (s.running) snprintf(s.note, sizeof s.note, "%s", op_note_);
  return s;
}

void WriteService::op_tick_(uint32_t now) {
  if (!worker_->running()) { op_finish_(); return; }
  if (op_opt_.web && web_lost_(now) && !op_abort_req_) op_abort_("se perdio la conexion con la pagina");
  switch (op_wait_) {
    case OpWait::NONE:
      worker_->resume();
      break;
    case OpWait::TIME:
      if ((int32_t)(now - op_until_) >= 0 || op_abort_req_) {
        op_wait_ = OpWait::NONE;
        worker_->resume();
      }
      break;
    case OpWait::USER:
      if (!typed_ok_ && !op_abort_req_ && (uint32_t)(now - op_t_user_) >= (uint32_t)HART_FIXED_CURRENT_IDLE_MS) {
        char why[80];
        snprintf(why, sizeof why, "nadie tecleo la lectura del multimetro en %lu min",
                 (unsigned long)(HART_FIXED_CURRENT_IDLE_MS / 60000u));
        op_abort_(why);
      }
      if (typed_ok_ || op_abort_req_) {
        op_wait_ = OpWait::NONE;
        worker_->resume();
      }
      break;
    case OpWait::TX:
      op_tx_tick_(now);
      break;
  }
  if (state_ == State::OPERATING && !worker_->running()) op_finish_();
}

void WriteService::op_tx_tick_(uint32_t now) {
  if (!op_tx_sent_) {
    if (m_.busy()) return;
    m_.clear();
    bool exit = is_exit_req_(op_req_);
    // Cada petición pasa por check_write() con el contexto de AHORA (si apagan el DIP a la
    // mitad, ya no sale nada más); la salida de corriente fija, con el de la entrada.
    hart::GuardContext c = exit ? out_ctx_ : ctx_(cache_.get(op_poll_), op_opt_);
    hart::GuardResult g = hart::check_write(op_req_, c);
    if (g == hart::GuardResult::OK && !exit && c.device_id != out_ctx_.device_id) g = hart::GuardResult::DEVICE_CHANGED;
    const char* why = nullptr;
    if (g != hart::GuardResult::OK) why = hart::guard_text(g);
    else if (m_.listen_only()) why = "modo escucha activo: la placa no transmite";
    else if (!m_.request_write_(op_addr_, op_req_)) why = "el maestro no acepto la trama";
    if (why) {
      con_.printf("[escritura] no se envio el cmd %u: %s\n", op_req_.cmd, why);
      if (!exit) op_abort_(why);
      op_tx_ok_ = false;
      op_wait_ = OpWait::NONE;
      worker_->resume();
      return;
    }
    res_.sent = true;
    op_tx_sent_ = true;
    return;
  }
  if (!m_.done()) return;
  op_tx_ok_ = m_.result() == HartMaster::Result::OK;
  if (op_tx_ok_) op_resp_ = m_.response();
  m_.clear();
  if (op_tx_ok_ && op_req_.cmd == hart::CMD_FIXED_CURRENT &&
      hart::classify_rc(op_req_.cmd, op_resp_.response_code()) == hart::RcClass::OK) {
    if (is_exit_req_(op_req_)) {
      fixed_exited_(res_.field == WriteField::CURRENT_TRIM ? "fin del ajuste" : "fin de la prueba de lazo");
    } else {
      fixed_entered_(op_poll_, op_addr_, out_ctx_.device_id, res_.tag, op_level_, out_ctx_, op_opt_.web, now);
      con_.printf("[%s] dir %u en %.3f mA fijos\n", op_tag(res_.field), op_poll_, op_level_);
    }
  }
  if (fixed_.active) touch_fixed_(now);
  op_wait_ = OpWait::NONE;
  worker_->resume();
}

void WriteService::op_finish_() {
  release_();
  res_.answered = true;
  res_.fixed_exit_ok = !(fixed_.active && fixed_.poll == op_poll_);
  char* t = res_.text;
  size_t cap = sizeof res_.text, k = 0;
  if (res_.field == WriteField::CURRENT_TRIM) {
    const hart::TrimResult& r = res_.trim;
    res_.cmd = r.last_cmd;
    res_.rc = r.last_rc;
    res_.ok = r.ok && res_.fixed_exit_ok;
    res_.verified = r.ok;
    if (r.ok) {
      k += (size_t)snprintf(t + k, cap - k, "Ajuste 4-20 mA OK: 4 mA media %.3f -> %.3f mA; 20 mA media %.3f -> %.3f mA",
                            r.zero_before, r.zero_after, r.gain_before, r.gain_after);
      snprintf(res_.reread, sizeof res_.reread, "4 mA = %.3f mA, 20 mA = %.3f mA", r.zero_after, r.gain_after);
    } else {
      k += (size_t)snprintf(t + k, cap - k, "Ajuste 4-20 mA NO terminado: %s", r.error ? r.error : "?");
      snprintf(res_.reread, sizeof res_.reread, "sin ajustar");
    }
  } else {
    bool all = res_.npoints > 0;
    k += (size_t)snprintf(t + k, cap - k, "Prueba de lazo:");
    size_t r = 0;
    for (uint8_t i = 0; i < res_.npoints; i++) {
      const hart::LoopCheckPoint& p = res_.points[i];
      all = all && p.ok;
      bool tried = p.set_ma >= 0.0f;
      float sp = tried ? p.set_ma : pend_.points[i];
      float err = p.measured_ma - sp;
      if (fabsf(err) < 0.0005f) err = 0.0f;     // sin "-0.000"
      const char* sep = i + 1 < res_.npoints ? ";" : "";
      if (k < cap) {
        if (p.ok) k += (size_t)snprintf(t + k, cap - k, " %.3f -> %.3f mA (%+.3f)%s", sp, p.measured_ma, err, sep);
        else if (tried) k += (size_t)snprintf(t + k, cap - k, " %.3f -> sin medida%s", sp, sep);
        else k += (size_t)snprintf(t + k, cap - k, " %.3f -> no se probo%s", sp, sep);
      }
      if (p.ok && r < sizeof res_.reread)
        r += (size_t)snprintf(res_.reread + r, sizeof res_.reread - r, "%s%.3f", r ? " / " : "", p.measured_ma);
    }
    res_.ok = all && res_.fixed_exit_ok;
    res_.verified = all;
    if (!all && k < cap) k += (size_t)snprintf(t + k, cap - k, ". NO se completo");
  }
  if (op_abort_why_[0] && k < cap) k += (size_t)snprintf(t + k, cap - k, " (%s)", op_abort_why_);
  if (k < cap)
    snprintf(t + k, cap - k, "%s", res_.fixed_exit_ok ? ". Salio de corriente fija"
                                                      : ". ATENCION: no confirmo la salida de corriente fija");
  state_ = State::DONE;
  con_.printf("[escritura] dir %u '%s' %s\n", res_.poll, res_.tag, res_.text);
  if (!res_.fixed_exit_ok) request_exit("la operacion no confirmo la salida");
}

}  // namespace app

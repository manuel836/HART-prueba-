// hart_service.cpp — ver hart_service.h
#include "hart_service.h"
#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace app {

static const uint8_t INFO_CMDS[] = {13, 20, 15, 12, 14, 16};
static const uint8_t PV_CMDS[] = {3, 2};
static const int N_INFO = sizeof INFO_CMDS / sizeof INFO_CMDS[0];
static const int N_PV = sizeof PV_CMDS / sizeof PV_CMDS[0];

static bool parse_uint(const char* s, uint32_t max, uint32_t& out) {
  if (!s || !*s) return false;
  char* end = nullptr;
  unsigned long v = strtoul(s, &end, 10);
  if (*end != '\0' || v > max) return false;
  out = (uint32_t)v;
  return true;
}

static int hex_nibble(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  c = (char)tolower((unsigned char)c);
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}

static const char* text_or(const char* t, const char* def) { return t ? t : def; }

// HART 7: tipo expandido de 16 bits; HART 5/6: tipo de 8 bits
static unsigned device_type_of(const hart::Cmd0& c) {
  return c.hart_revision >= 7 ? c.expanded_device_type : c.device_type();
}

// ------------------------------------------------------------------ registro
void HartService::register_commands(Cli& cli) {
  if (!listener_set_) { m_.set_listener(on_frame_, this); listener_set_ = true; }
  cli.add("scan", "scan [max]", "busca equipos HART en las direcciones 0..max (por defecto solo la 0)", cmd_scan_, this);
  cli.add("info", "info [dir]", "identificacion, TAG, rango, mensaje y sensor del equipo", cmd_info_, this);
  cli.add("pv", "pv [dir]", "PV, corriente y % del equipo contra la medicion de la placa", cmd_pv_, this);
  cli.add("status", "status [dir]", "estado adicional del equipo (cmd 48)", cmd_status_, this);
  cli.add("raw", "raw <dir> <cmd> [hex]", "manda un comando de LECTURA y muestra la respuesta", cmd_raw_, this);
  cli.add("bench", "bench <n> [dir]", "n lecturas seguidas del cmd 3: porcentaje de exito", cmd_bench_, this);
  cli.add("sniff", "sniff on|off", "modo escucha: muestra las tramas del lazo y NO transmite", cmd_sniff_, this);
  cli.add("stats", "stats", "estadisticas del maestro HART", cmd_stats_, this);
  cli.add("stop", "stop", "cancela la operacion HART en curso", cmd_stop_, this);
}

// ------------------------------------------------------------ operaciones
bool HartService::yield_for_write() {
  if (op_ == Op::LIVE) end_live_();
  return op_ == Op::NONE;
}

bool HartService::store_response(uint8_t poll, uint8_t cmd, const hart::Frame& f) {
  DeviceInfo* d = cache_.get(poll);
  return d && store_(*d, cmd, f);
}

bool HartService::can_start_() {
  if (m_.reserved()) { con_.write("[hart] hay una escritura en curso: espera a que termine\n"); return false; }
  if (op_ == Op::LIVE) end_live_();        // la lectura en vivo de la web cede el paso
  if (op_ != Op::NONE) { con_.write("[hart] hay una operacion en curso (stop para cancelarla)\n"); return false; }
  if (m_.listen_only()) { con_.write("[hart] modo escucha activo: la placa no transmite (sniff off para salir)\n"); return false; }
  if (m_.busy() && !stale_) { con_.write("[hart] el maestro esta ocupado con una prueba del modem (selftest)\n"); return false; }
  return true;
}

const char* HartService::op_name() const {
  switch (op_) {
    case Op::NONE: return "";
    case Op::SCAN: return "scan";
    case Op::INFO: return "info";
    case Op::PV: return "pv";
    case Op::STATUS: return "status";
    case Op::RAW: return "raw";
    case Op::BENCH: return "bench";
    case Op::LIVE: return "live";
  }
  return "";
}

bool HartService::scanning(uint8_t& cur, uint8_t& last) const {
  if (op_ != Op::SCAN) return false;
  cur = poll_;
  last = poll_end_;
  return true;
}

void HartService::set_msg_(const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(msg_, sizeof msg_, fmt, ap);
  va_end(ap);
  msg_seq_++;
}

float HartService::LiveStats::rate_hz() const {
  if (pv_n < 2) return 0.0f;
  uint32_t newest = pv_t[(pv_i + 7) % 8];
  uint32_t oldest = pv_t[(pv_i + 8 - pv_n) % 8];
  uint32_t dt = newest - oldest;
  return dt ? 1000.0f * (float)(pv_n - 1) / (float)dt : 0.0f;
}

// --------------------------------------------------------- lectura en vivo
bool HartService::start_live(uint8_t poll) {
  if (m_.listen_only() || m_.reserved() || !cache_.get(poll)) return false;
  if (op_ == Op::LIVE && poll_ == poll) {  // la página sigue mirando: se renueva el permiso
    live_until_ = now_ + HART_LIVE_LEASE_MS;
    note_activity_();
    return true;
  }
  if (op_ != Op::NONE && op_ != Op::LIVE) return false;   // scan, info, ... tienen prioridad
  if (op_ == Op::LIVE) end_live_();
  if (m_.busy() && !stale_) return false;  // autoprueba del módem en curso
  begin_(Op::LIVE, poll);
  live_ = LiveStats();
  live_.poll = poll;
  live_.t_start = now_;
  live_until_ = now_ + HART_LIVE_LEASE_MS;
  return true;
}

// Termina la lectura en vivo SIN cortar la trama en curso: su respuesta llega, se guarda en
// la caché y la siguiente operación empieza después (nada de tramas truncadas en el lazo).
void HartService::end_live_() {
  if (op_ != Op::LIVE) return;
  if (waiting_) {
    stale_ = true;
    stale_poll_ = poll_;
    stale_cmd_ = cur_cmd_;
  }
  op_ = Op::NONE;
}

void HartService::live_result_(HartMaster::Result r, const hart::Frame& f) {
  live_.reads++;
  DeviceInfo* d = cache_.get(poll_);
  bool ok = r == HartMaster::Result::OK && d && store_(*d, cur_cmd_, f);
  if (ok) {
    live_.ok++;
    if (cur_cmd_ == 1 || cur_cmd_ == 3) {
      live_.pv_t[live_.pv_i] = now_;
      live_.pv_i = (uint8_t)((live_.pv_i + 1) % 8);
      if (live_.pv_n < 8) live_.pv_n++;
    }
    if (live_.fails_in_row >= LIVE_REPORT_AFTER) con_.printf("[hart] en vivo: dir %u responde de nuevo\n", poll_);
    live_.fails_in_row = 0;
    live_.last_error[0] = '\0';
    return;
  }
  live_.fails_in_row++;
  if (r == HartMaster::Result::OK)
    snprintf(live_.last_error, sizeof live_.last_error, "cmd %u: rc %u (%s)", cur_cmd_, f.response_code(),
             hart::response_code_text(f.response_code()));
  else
    snprintf(live_.last_error, sizeof live_.last_error, "cmd %u: %s (%u intento%s)", cur_cmd_, master_result_text(r),
             m_.attempts(), m_.attempts() == 1 ? "" : "s");
  if (live_.fails_in_row == LIVE_REPORT_AFTER) {
    con_.printf("[hart] en vivo: dir %u %s\n", poll_, live_.last_error);
    if (r == HartMaster::Result::NO_RESPONSE) con_.printf("%s\n", hint_no_device());
  }
}

bool HartService::begin_(Op op, uint8_t poll) {
  op_ = op;
  poll_ = poll;
  step_ = 0;
  if (!stale_) waiting_ = false;           // si queda una trama de la lectura en vivo, se espera
  found_ = 0;
  t_start_ = now_;
  const DeviceInfo* d = cache_.get(poll);
  identified_ = op != Op::SCAN && d != nullptr;
  note_activity_();
  return true;
}

bool HartService::start_scan(uint8_t max_poll) {
  if (!can_start_()) return false;
  if (max_poll > 63) max_poll = 63;
  cache_.clear();
  begin_(Op::SCAN, 0);
  poll_end_ = max_poll;
  con_.printf("[hart] buscando equipos en las direcciones 0..%u...\n", max_poll);
  return true;
}

bool HartService::start_info(uint8_t poll) { return can_start_() && begin_(Op::INFO, poll); }
bool HartService::start_pv(uint8_t poll) { return can_start_() && begin_(Op::PV, poll); }
bool HartService::start_status(uint8_t poll) { return can_start_() && begin_(Op::STATUS, poll); }

bool HartService::start_raw(uint8_t poll, uint8_t cmd, const uint8_t* data, uint8_t n) {
  if (!hart::is_read_command(cmd)) {
    if (hart::is_known_write_command(cmd) || (cmd >= 128 && cmd <= 253))
      con_.printf("[hart] el cmd %u es de ESCRITURA (%s): raw solo manda lecturas. Las escrituras llegan "
                  "en la fase S5, con sus candados\n", cmd, text_or(hart::write_command_name(cmd), "especifico"));
    else
      con_.printf("[hart] el cmd %u no es una lectura conocida: se trata como escritura (CLAUDE.md 2.1) "
                  "y raw no lo manda\n", cmd);
    return false;
  }
  if (n > sizeof raw_data_ || !can_start_()) return false;
  begin_(Op::RAW, poll);
  raw_cmd_ = cmd;
  raw_n_ = n;
  if (n) memcpy(raw_data_, data, n);
  if (cmd == 0) identified_ = true;        // el cmd 0 va con dirección de sondeo
  return true;
}

bool HartService::start_bench(uint32_t n, uint8_t poll) {
  if (n == 0 || !can_start_()) return false;
  begin_(Op::BENCH, poll);
  bench_n_ = n;
  bench_done_ = bench_ok_ = bench_first_ = bench_retries_ = 0;
  memset(bench_fail_, 0, sizeof bench_fail_);
  con_.printf("[hart] bench: %lu lecturas del cmd 3 a la direccion %u...\n", (unsigned long)n, poll);
  return true;
}

void HartService::stop() {
  if (op_ == Op::NONE) { con_.write("[hart] no hay operacion en curso\n"); return; }
  m_.cancel();
  m_.clear();
  op_ = Op::NONE;
  waiting_ = false;
  stale_ = false;
  con_.write("[hart] operacion cancelada\n");
}

void HartService::set_sniff(bool on) {
  if (on) {
    if (op_ != Op::NONE) stop();
    m_.set_listen_only(true);
    m_.clear();
    con_.write("[hart] modo escucha ACTIVADO: se muestran las tramas del lazo y la placa no transmite nada\n");
  } else {
    m_.set_listen_only(false);
    con_.write("[hart] modo escucha desactivado\n");
  }
}

void HartService::finish_() {
  op_ = Op::NONE;
  waiting_ = false;
}

bool HartService::issue_(uint8_t cmd, bool use_long, const uint8_t* data, uint8_t n, bool once_on_silence) {
  hart::Address a = hart::Address::polling(poll_, m_.primary());
  if (use_long) {
    const DeviceInfo* d = cache_.get(poll_);
    if (!d) { finish_(); return false; }
    a = d->long_addr;
  }
  cur_cmd_ = cmd;
  if (!m_.request(a, cmd, data, n, once_on_silence)) {
    con_.printf("[hart] no se pudo mandar el cmd %u\n", cmd);
    finish_();
    return false;
  }
  waiting_ = true;
  return true;
}

void HartService::tick(uint32_t now) {
  now_ = now;
  if (stale_) {                            // la última trama de la lectura en vivo
    if (!m_.done() && m_.busy()) return;
    if (m_.done() && m_.result() == HartMaster::Result::OK) {
      if (DeviceInfo* d = cache_.get(stale_poll_)) store_(*d, stale_cmd_, m_.response());
    }
    m_.clear();
    stale_ = false;
    waiting_ = false;
  }
  if (op_ == Op::NONE) return;
  if (waiting_) {
    if (!m_.done()) return;
    waiting_ = false;
    on_result_(now);
    m_.clear();
    if (op_ == Op::NONE) return;
  }
  advance_(now);
}

void HartService::advance_(uint32_t now) {
  (void)now;
  if (op_ == Op::SCAN) {
    if (poll_ > poll_end_) {
      float s = (float)(now_ - t_start_) / 1000.0f;
      if (found_ == 0)
        set_msg_("scan: ningun equipo respondio en 0..%u (%.1f s). %s", poll_end_, s, hint_no_device());
      else
        set_msg_("scan: %d equipo(s) en 0..%u (%.1f s)", found_, poll_end_, s);
      con_.printf("[hart] %s\n", msg_);
      finish_();
      return;
    }
    // Barrido de varias direcciones: una dirección callada se intenta una vez (0..63 en
    // menos de un minuto en vez de ~100 s); si se oye algo, se reintenta como siempre.
    if (step_ == 0) issue_(0, false, nullptr, 0, poll_end_ > 0);
    else issue_(13, true);
    return;
  }
  if (!identified_) { issue_(0, false); return; }
  DeviceInfo* d = cache_.get(poll_);
  switch (op_) {
    case Op::LIVE: {
      if ((int32_t)(now_ - live_until_) >= 0 || !d) { finish_(); return; }   // la página dejó de pedirla
      uint8_t cmd = 1;                                  // PV: la respuesta más corta
      if (!d->has3 || (uint32_t)(now_ - d->t3) >= HART_LIVE_CMD3_MS) cmd = 3;
      else if (!d->has2 || (uint32_t)(now_ - d->t2) >= HART_LIVE_CMD2_MS) cmd = 2;
      issue_(cmd, true);
      return;
    }
    case Op::INFO:
      while (step_ < N_INFO && INFO_CMDS[step_] == 20 && d && d->c0.hart_revision < 6) step_++;   // TAG largo: HART 6+
      if (step_ >= N_INFO) {
        if (d) { d->info_done = true; report_info_(*d); }
        finish_();
        return;
      }
      issue_(INFO_CMDS[step_], true);
      return;
    case Op::PV:
      if (step_ >= N_PV) { if (d) report_pv_(*d); finish_(); return; }
      issue_(PV_CMDS[step_], true);
      return;
    case Op::STATUS:
    case Op::RAW:
      if (step_ >= 1) { finish_(); return; }
      if (op_ == Op::STATUS) issue_(48, true);
      else issue_(raw_cmd_, raw_cmd_ != 0, raw_data_, raw_n_);
      return;
    case Op::BENCH:
      if (bench_done_ >= bench_n_) {
        float s = (float)(now_ - t_start_) / 1000.0f;
        float first = 100.0f * (float)bench_first_ / (float)bench_n_;
        float total = 100.0f * (float)bench_ok_ / (float)bench_n_;
        con_.printf("[hart] bench: %lu transacciones: %lu OK (%lu a la primera = %.2f %%; con reintentos "
                    "%.2f %%), reintentos %lu\n",
                    (unsigned long)bench_n_, (unsigned long)bench_ok_, (unsigned long)bench_first_, first, total,
                    (unsigned long)bench_retries_);
        con_.printf("[hart] bench: fallas: sin respuesta %lu, tramas malas %lu, error de com. %lu, ocupado %lu; "
                    "%.1f s (%.0f ms por transaccion)\n",
                    (unsigned long)bench_fail_[(int)HartMaster::Result::NO_RESPONSE],
                    (unsigned long)bench_fail_[(int)HartMaster::Result::BAD_FRAME],
                    (unsigned long)bench_fail_[(int)HartMaster::Result::COMM_ERROR],
                    (unsigned long)bench_fail_[(int)HartMaster::Result::DEVICE_BUSY], s,
                    1000.0f * s / (float)bench_n_);
        finish_();
        return;
      }
      issue_(3, true);
      return;
    default:
      finish_();
      return;
  }
}

void HartService::on_result_(uint32_t now) {
  (void)now;
  HartMaster::Result r = m_.result();
  const hart::Frame& f = m_.response();
  if (r == HartMaster::Result::CANCELLED) { finish_(); return; }

  if (op_ == Op::SCAN) {
    if (step_ == 0) {
      if (r == HartMaster::Result::OK) {
        DeviceInfo& d = cache_.upsert(poll_);
        store_(d, 0, f);
        if (d.long_addr.is_long) { found_++; step_ = 1; return; }
        cache_.forget(poll_);
        con_.printf("[hart] dir %u: respuesta al cmd 0 sin identificacion valida (rc %u: %s)\n", poll_,
                    f.response_code(), hart::response_code_text(f.response_code()));
      } else if (r != HartMaster::Result::NO_RESPONSE) {
        report_failure_(0);
      }
      poll_++;
      return;
    }
    DeviceInfo* d = cache_.get(poll_);
    if (d) {
      if (r == HartMaster::Result::OK) store_(*d, 13, f);
      report_found_(*d);
    }
    poll_++;
    step_ = 0;
    return;
  }

  if (op_ == Op::LIVE) { live_result_(r, f); return; }

  if (cur_cmd_ == 0 && !identified_) {     // identificación previa (cmd 0 con dirección de sondeo)
    if (r == HartMaster::Result::OK) {
      DeviceInfo& d = cache_.upsert(poll_);
      store_(d, 0, f);
      if (d.long_addr.is_long) { identified_ = true; return; }
      cache_.forget(poll_);
    }
    report_failure_(0);
    if (r == HartMaster::Result::NO_RESPONSE) hint_no_device_();
    finish_();
    return;
  }

  DeviceInfo* d = cache_.get(poll_);
  if (op_ == Op::BENCH) {
    bench_done_++;
    bench_retries_ += m_.attempts() > 0 ? (uint32_t)(m_.attempts() - 1) : 0u;
    if (r == HartMaster::Result::OK) {
      bench_ok_++;
      if (m_.attempts() == 1) bench_first_++;
      if (d) store_(*d, 3, f);
    } else if ((int)r < 8) {
      bench_fail_[(int)r]++;
    }
    return;
  }

  if (r != HartMaster::Result::OK) {
    report_failure_(cur_cmd_);
    if (r == HartMaster::Result::NO_RESPONSE) hint_no_device_();
    finish_();
    return;
  }

  uint8_t rc = f.response_code();
  if (op_ == Op::RAW) {
    char line[200];
    int k = snprintf(line, sizeof line, "[hart] raw dir %u cmd %u -> rc %u (%s)  estado 0x%02X  datos(%u):", poll_,
                     cur_cmd_, rc, hart::response_code_text(rc), f.device_status(), f.payload_len());
    con_.write(line);
    for (uint8_t i = 0; i < f.payload_len(); i++) con_.printf(" %02X", f.payload()[i]);
    con_.write("\n");
    (void)k;
    step_++;
    return;
  }

  bool ok = d && store_(*d, cur_cmd_, f);
  if (!ok && !(op_ == Op::INFO && (cur_cmd_ == 20 || cur_cmd_ == 16) && rc == 64)) {
    con_.printf("[hart] dir %u cmd %u: rc %u (%s)\n", poll_, cur_cmd_, rc, hart::response_code_text(rc));
  }
  if (op_ == Op::STATUS && ok) {
    char st[160];
    hart::device_status_text(d->last_status, st, sizeof st);
    con_.printf("[hart] dir %u '%s' estado adicional (cmd 48, %u bytes):", poll_, tag_of_(*d), d->st48_len);
    for (uint8_t i = 0; i < d->st48_len; i++) con_.printf(" %02X", d->st48[i]);
    con_.printf("  | estado del equipo 0x%02X (%s)\n", d->last_status, st);
  }
  if (op_ == Op::PV && !ok) { finish_(); return; }
  step_++;
}

bool HartService::store_(DeviceInfo& d, uint8_t cmd, const hart::Frame& f) {
  const uint8_t* p = f.payload();
  uint8_t n = f.payload_len();
  if (cmd == 0) {
    hart::Cmd0 c;
    if (!hart::decode_cmd0(p, n, c)) return false;
    if (c.device_id != d.c0.device_id || c.manufacturer() != d.c0.manufacturer() ||
        c.expanded_device_type != d.c0.expanded_device_type) {
      uint8_t poll = d.poll;               // otro equipo en esa dirección: se olvida lo leído
      d = DeviceInfo();
      d.present = true;
      d.poll = poll;
    }
    d.c0 = c;
    d.long_addr = hart::Address::from_cmd0(p, n, m_.primary());
  }
  d.last_status = f.device_status();
  d.t_seen = now_;
  switch (cmd) {
    case 0: return true;
    case 1:
      if (!hart::decode_cmd1(p, n, d.c1)) return false;
      d.t1 = now_;
      return d.has1 = true;
    case 2:
      if (!hart::decode_cmd2(p, n, d.c2)) return false;
      d.t2 = now_;
      return d.has2 = true;
    case 3:
      if (!hart::decode_cmd3(p, n, d.c3)) return false;
      d.t3 = now_;
      return d.has3 = true;
    case 12: return d.has12 = hart::decode_cmd12(p, n, d.c12);
    case 13: return d.has13 = hart::decode_cmd13(p, n, d.c13);
    case 14: return d.has14 = hart::decode_cmd14(p, n, d.c14);
    case 15: return d.has15 = hart::decode_cmd15(p, n, d.c15);
    case 20: return d.has20 = hart::decode_cmd20(p, n, d.c20);
    case 16:                               // número de ensamble final: 3 bytes
      if (f.response_code() != 0 || n < 3) return false;
      d.final_assembly = hart::be_u24(p);
      return d.has16 = true;
    case 48:
      if (f.response_code() != 0) return false;
      d.st48_len = n > sizeof d.st48 ? (uint8_t)sizeof d.st48 : n;
      memcpy(d.st48, p, d.st48_len);
      return d.has48 = true;
  }
  return false;
}

// ------------------------------------------------------------------- reportes
const char* HartService::tag_of_(const DeviceInfo& d) const { return d.has13 ? d.c13.tag : "?"; }

uint8_t HartService::default_poll_() const {
  const DeviceInfo* d = cache_.first();
  return d ? d->poll : 0;
}

void HartService::report_found_(const DeviceInfo& d) {
  con_.printf("[hart] dir %u: %s (0x%02X) tipo 0x%0*X ID %06lX HART %u  TAG '%s'\n", d.poll,
              text_or(hart::manufacturer_text(d.c0.manufacturer()), "?"), d.c0.manufacturer(),
              d.c0.hart_revision >= 7 ? 4 : 2, device_type_of(d.c0), (unsigned long)d.c0.device_id,
              d.c0.hart_revision, tag_of_(d));
}

void HartService::report_info_(const DeviceInfo& d) {
  const hart::Cmd0& c = d.c0;
  con_.printf("[hart] equipo en la direccion %u (HART %u)\n", d.poll, c.hart_revision);
  con_.printf("  fabricante: %s (0x%02X)  tipo 0x%0*X  ID %06lX  rev. equipo %u  software %u  hardware %u\n",
              text_or(hart::manufacturer_text(c.manufacturer()), "?"), c.manufacturer(),
              c.hart_revision >= 7 ? 4 : 2, device_type_of(c),
              (unsigned long)c.device_id, c.device_revision, c.software_revision, c.hardware_revision);
  if (d.has13) {
    con_.printf("  TAG: '%s'", d.c13.tag);
    if (d.has20) {
      char u[70];
      latin1_to_utf8(d.c20.long_tag, u, sizeof u);
      con_.printf("  TAG largo: '%s'", u);
    }
    con_.printf("\n  descriptor: '%s'  fecha: %02u/%02u/%u\n", d.c13.descriptor, d.c13.day, d.c13.month, d.c13.year);
  }
  if (d.has12 && d.c12.message[0]) con_.printf("  mensaje: '%s'\n", d.c12.message);
  if (d.has15) {
    const hart::Cmd15& r = d.c15;
    con_.printf("  rango: %.3f .. %.3f %s  amortiguamiento: %.2f s  funcion: %s  alarma: %s\n", r.lrv, r.urv,
                text_or(hart::unit_text(r.range_units), "?"), r.damping_s,
                text_or(hart::transfer_function_text(r.transfer_fn), "?"),
                text_or(hart::alarm_selection_text(r.alarm_code), "?"));
    con_.printf("  proteccion contra escritura: %s\n", text_or(hart::write_protect_text(r.write_protect), "?"));
  }
  if (d.has14) {
    con_.printf("  sensor: serie %lu  limites %.4g .. %.4g %s  span minimo %.4g\n", (unsigned long)d.c14.sensor_serial,
                d.c14.lower_limit, d.c14.upper_limit, text_or(hart::unit_text(d.c14.units), "?"), d.c14.min_span);
  }
  if (d.has16) con_.printf("  numero de ensamble final: %lu\n", (unsigned long)d.final_assembly);
  con_.printf("  preambulos que pide: %u", c.min_preambles_m2s);
  if (c.has_h6) con_.printf("  contador de cambios de configuracion: %u", c.config_change_counter);
  con_.write("\n");
  // Bits de estado de la última respuesta (p. ej. 0x08 = corriente de lazo FIJA: un equipo
  // que quedó fijo antes de un reinicio de la placa se saca con 'wr <dir> corriente 0')
  if (d.last_status) {
    char st[160];
    hart::device_status_text(d.last_status, st, sizeof st);
    con_.printf("  estado: 0x%02X (%s)%s\n", d.last_status, st,
                (d.last_status & 0x08) ? ": para sacarlo, 'wr <dir> corriente 0'" : "");
  }
}

void HartService::report_pv_(const DeviceInfo& d) {
  if (!d.has3) return;
  const hart::Cmd3& c = d.c3;
  con_.printf("[hart] dir %u '%s': PV=%.3f %s  I=%.3f mA", d.poll, tag_of_(d), c.value[0],
              text_or(hart::unit_text(c.units[0]), "?"), c.current_ma);
  if (d.has2) con_.printf("  %%=%.2f", d.c2.percent);
  if (c.n_vars >= 2) con_.printf("  SV=%.3f %s", c.value[1], text_or(hart::unit_text(c.units[1]), "?"));
  con_.printf("  estado=0x%02X", d.last_status);
  if (d.last_status) {
    char st[160];
    hart::device_status_text(d.last_status, st, sizeof st);
    con_.printf(" (%s)", st);
  }
  con_.write("\n");
  if (!meas_) return;
  hart::LoopMeasurement m;
  if (!meas_->get(m)) { con_.write("[hart]   lazo medido por la placa: sin medicion (ADS1115)\n"); return; }
  if (fabsf(m.loop_ma) < 0.5f) {
    con_.write("[hart]   lazo medido por la placa: no aplica (en modo LAZO la corriente no pasa por el shunt)\n");
    return;
  }
  if (d.poll != 0 || cache_.count() > 1) {   // multidrop: el lazo lleva la suma de todos los equipos
    con_.printf("[hart]   lazo medido por la placa: %.3f mA (multidrop: es la suma de todos los equipos; no se compara)\n",
                m.loop_ma);
    return;
  }
  con_.printf("[hart]   lazo medido por la placa: %.3f mA (dif %+.3f mA)\n", m.loop_ma, m.loop_ma - c.current_ma);
}

void HartService::report_failure_(uint8_t cmd) {
  HartMaster::Result r = m_.result();
  uint8_t n = m_.attempts();
  const char* what = "";
  switch (r) {
    case HartMaster::Result::BAD_FRAME: what = ": revisa ruido, amplitud y la resistencia de 250 ohm del lazo"; break;
    case HartMaster::Result::COMM_ERROR: what = ": revisa la amplitud de TX y los preambulos"; break;
    case HartMaster::Result::DEVICE_BUSY: what = ": intenta de nuevo en unos segundos"; break;
    default: break;
  }
  set_msg_("dir %u cmd %u: %s (%u intento%s)%s", poll_, cmd, master_result_text(r), n, n == 1 ? "" : "s", what);
  con_.printf("[hart] %s\n", msg_);
}

const char* HartService::hint_no_device() const {
  if (!meas_ || !loop_) return "Revisa las conexiones y la resistencia de 250 ohm del lazo";
  hart::LoopMeasurement m;
  if (!meas_->get(m)) return "Sin medicion (ADS1115): no se puede saber si el lazo esta alimentado";
  if (!loop_->powered() && fabsf(m.terminal_v) < 2.0f && fabsf(m.loop_ma) < 0.5f)
    return "El lazo no tiene voltaje: en banco usa 'power on' (modo ALIMENTAR); en un lazo vivo revisa las conexiones";
  if (loop_->powered() && m.loop_ma < 3.5f) return "No circula corriente: revisa que el transmisor este conectado";
  return "Revisa la resistencia de 250 ohm, la polaridad y, si es multidrop, prueba 'scan 15'";
}

void HartService::hint_no_device_() {
  const char* h = hint_no_device();
  con_.printf("%s\n", h);
  // el resumen de la operación lleva también la pista (para la web)
  size_t k = strlen(msg_);
  if (k + 3 < sizeof msg_) snprintf(msg_ + k, sizeof msg_ - k, ". %s", h);
}

// ------------------------------------------------------------- modo escucha
void HartService::on_frame_(void* ctx, const hart::Frame& f, bool own_echo, uint32_t now) {
  HartService& s = *static_cast<HartService*>(ctx);
  if (!s.m_.listen_only() && !s.frames_) return;
  char d[520];
  hart::describe_frame(f, d, sizeof d);
  if (s.frames_) s.frames_->add(now, d, own_echo ? 1 : 0);
  if (!s.m_.listen_only()) return;
  char line[700];
  size_t k = (size_t)snprintf(line, sizeof line, "[sniff] %9.3f s %s", (double)now / 1000.0, own_echo ? "(eco) " : "");
  for (const char* p = d; *p && k + 12 < sizeof line; p++) {
    if (*p == '\n') { memcpy(line + k, "\n         ", 10); k += 10; }
    else line[k++] = *p;
  }
  line[k++] = '\n';
  line[k] = '\0';
  s.con_.write(line);
}

// --------------------------------------------------------------- comandos
static bool arg_poll(HartService& s, hal::Console& con, int argc, char** argv, int i, uint8_t def, uint8_t& poll) {
  (void)s;
  if (argc <= i) { poll = def; return true; }
  uint32_t v = 0;
  if (!parse_uint(argv[i], 63, v)) { con.printf("direccion invalida '%s' (0..63)\n", argv[i]); return false; }
  poll = (uint8_t)v;
  return true;
}

void HartService::cmd_scan_(void* ctx, int argc, char** argv) {
  HartService& s = *static_cast<HartService*>(ctx);
  s.note_activity_();
  uint8_t mx = 0;
  if (!arg_poll(s, s.con_, argc, argv, 1, 0, mx)) return;
  s.start_scan(mx);
}

void HartService::cmd_info_(void* ctx, int argc, char** argv) {
  HartService& s = *static_cast<HartService*>(ctx);
  s.note_activity_();
  uint8_t p = 0;
  if (arg_poll(s, s.con_, argc, argv, 1, s.default_poll_(), p)) s.start_info(p);
}

void HartService::cmd_pv_(void* ctx, int argc, char** argv) {
  HartService& s = *static_cast<HartService*>(ctx);
  s.note_activity_();
  uint8_t p = 0;
  if (arg_poll(s, s.con_, argc, argv, 1, s.default_poll_(), p)) s.start_pv(p);
}

void HartService::cmd_status_(void* ctx, int argc, char** argv) {
  HartService& s = *static_cast<HartService*>(ctx);
  s.note_activity_();
  uint8_t p = 0;
  if (arg_poll(s, s.con_, argc, argv, 1, s.default_poll_(), p)) s.start_status(p);
}

void HartService::cmd_raw_(void* ctx, int argc, char** argv) {
  HartService& s = *static_cast<HartService*>(ctx);
  s.note_activity_();
  uint32_t cmd = 0;
  uint8_t p = 0;
  if (argc < 3 || !arg_poll(s, s.con_, argc, argv, 1, 0, p) || !parse_uint(argv[2], 255, cmd)) {
    s.con_.write("uso: raw <dir> <cmd> [datos en hex]   (p. ej. raw 0 3, raw 0 48)\n");
    return;
  }
  uint8_t data[32];
  uint8_t n = 0;
  for (int i = 3; i < argc; i++) {
    const char* h = argv[i];
    size_t len = strlen(h);
    if (len % 2) { s.con_.printf("dato hexadecimal invalido '%s' (pares de digitos)\n", h); return; }
    for (size_t k = 0; k < len; k += 2) {
      int a = hex_nibble(h[k]), b = hex_nibble(h[k + 1]);
      if (a < 0 || b < 0 || n >= sizeof data) { s.con_.printf("dato hexadecimal invalido '%s'\n", h); return; }
      data[n++] = (uint8_t)(a * 16 + b);
    }
  }
  s.start_raw(p, (uint8_t)cmd, data, n);
}

void HartService::cmd_bench_(void* ctx, int argc, char** argv) {
  HartService& s = *static_cast<HartService*>(ctx);
  s.note_activity_();
  uint32_t n = 0;
  uint8_t p = 0;
  if (argc < 2 || !parse_uint(argv[1], 100000, n) || n == 0) { s.con_.write("uso: bench <n> [dir]   (n de 1 a 100000)\n"); return; }
  if (arg_poll(s, s.con_, argc, argv, 2, s.default_poll_(), p)) s.start_bench(n, p);
}

void HartService::cmd_sniff_(void* ctx, int argc, char** argv) {
  HartService& s = *static_cast<HartService*>(ctx);
  s.note_activity_();
  if (argc >= 2 && str_eq(argv[1], "on")) s.set_sniff(true);
  else if (argc >= 2 && str_eq(argv[1], "off")) s.set_sniff(false);
  else s.con_.printf("modo escucha %s (uso: sniff on|off)\n", s.sniffing() ? "ACTIVO" : "apagado");
}

void HartService::cmd_stats_(void* ctx, int argc, char** argv) {
  (void)argc; (void)argv;
  HartService& s = *static_cast<HartService*>(ctx);
  s.note_activity_();
  const HartMaster::Stats& t = s.m_.stats();
  s.con_.printf("[hart] maestro %s: peticiones %lu, OK %lu (%lu a la primera), intentos %lu, reintentos %lu, "
                "rechazadas %lu\n",
                s.m_.primary() ? "PRIMARIO" : "secundario", (unsigned long)t.requests, (unsigned long)t.ok,
                (unsigned long)t.ok_first_try, (unsigned long)t.attempts, (unsigned long)t.retries,
                (unsigned long)t.refused);
  s.con_.printf("[hart] intentos fallidos: sin respuesta %lu, tramas malas %lu, error de com. %lu, ocupado %lu\n",
                (unsigned long)t.no_response, (unsigned long)t.bad_frames, (unsigned long)t.comm_errors,
                (unsigned long)t.busy);
  s.con_.printf("[hart] tramas oidas en el lazo %lu (eco propio %lu, otras %lu, burst %lu); modo escucha %s; "
                "equipos en cache %d\n",
                (unsigned long)t.frames_seen, (unsigned long)t.own_echoes, (unsigned long)t.other_frames,
                (unsigned long)t.burst_frames, s.sniffing() ? "ACTIVO" : "apagado", s.cache_.count());
}

void HartService::cmd_stop_(void* ctx, int argc, char** argv) {
  (void)argc; (void)argv;
  HartService& s = *static_cast<HartService*>(ctx);
  s.note_activity_();
  s.stop();
}

}  // namespace app

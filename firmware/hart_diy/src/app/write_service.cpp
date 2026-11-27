// write_service.cpp — ver write_service.h
#include "write_service.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app.h"

namespace app {

// ------------------------------------------------------------------- campos
static const char* const FIELD_NAMES[] = {
    "tag", "descriptor", "fecha", "mensaje", "tag_largo", "ensamble",
    "rango", "urv_actual", "lrv_actual", "unidades", "amortiguamiento", "funcion", "cero"};

const char* write_field_name(WriteField f) {
  return (uint8_t)f < (uint8_t)WriteField::COUNT ? FIELD_NAMES[(uint8_t)f] : "?";
}

bool write_field_parse(const char* s, WriteField& f) {
  for (uint8_t i = 0; i < (uint8_t)WriteField::COUNT; i++)
    if (s && str_eq(s, FIELD_NAMES[i])) { f = (WriteField)i; return true; }
  return false;
}

bool unit_code_from_text(const char* s, uint8_t& code) {
  if (!s || !*s) return false;
  for (int c = 1; c < 250; c++) {
    const char* t = hart::unit_text((uint8_t)c);
    if (t && str_eq(t, s)) { code = (uint8_t)c; return true; }
  }
  if (str_eq(s, "C") || str_eq(s, "°C")) { code = 32; return true; }   // comodidad
  if (str_eq(s, "F") || str_eq(s, "°F")) { code = 33; return true; }
  return false;
}

static const char* text_or(const char* t, const char* def) { return t ? t : def; }
static const char* unit_or_num(uint8_t c, char* b, size_t n) {
  const char* t = hart::unit_text(c);
  if (t) return t;
  snprintf(b, n, "unidad %u", c);
  return b;
}

static bool parse_float_s(const char* s, float& out) { return parse_float(s, out) && isfinite(out); }

static bool parse_u32_s(const char* s, uint32_t max, uint32_t& out) {
  if (!s || !*s) return false;
  char* end = nullptr;
  unsigned long v = strtoul(s, &end, 10);
  if (*end || v > max) return false;
  out = (uint32_t)v;
  return true;
}

static const char* risk_text(hart::WriteRisk r) {
  switch (r) {
    case hart::WriteRisk::INFO: return "informativo (no mueve los 4-20 mA)";
    case hart::WriteRisk::CONFIG: return "cambia la medicion que ve el DCS";
    case hart::WriteRisk::FORCES_OUTPUT: return "fuerza la salida o reinicia el equipo";
  }
  return "?";
}

// ------------------------------------------------------------------ contexto
hart::GuardContext WriteService::ctx_(const DeviceInfo* d, bool bypass) const {
  hart::GuardContext c;
  c.compiled_in = HART_ALLOW_WRITES != 0;
  c.switch_on = app_.write_switch_on();
  // identificado = cmd 0 + cmd 15 de ESTE equipo leídos en esta sesión (y el resto de 'info'
  // para poder mostrar el antes y conservar lo que el comando reescribe junto)
  c.identified = d != nullptr && d->info_done && d->has15;
  if (d) {
    c.device_id = d->c0.device_id;
    c.hart_rev = d->c0.hart_revision;
    c.write_protect = d->has15 ? d->c15.write_protect : 0;
  }
  c.primary_master = m_.primary();
  c.loop_mode = app_.loop().mode();
  c.loop_ack = bypass;
  c.expert = false;                       // el modo experto llega en S5b
  return c;
}

void WriteService::describe_(const DeviceInfo& d, WriteField f, char* out, size_t n) const {
  char ub[16];
  switch (f) {
    case WriteField::TAG: snprintf(out, n, "TAG '%s'", d.has13 ? d.c13.tag : "?"); break;
    case WriteField::DESCRIPTOR: snprintf(out, n, "descriptor '%s'", d.has13 ? d.c13.descriptor : "?"); break;
    case WriteField::DATE:
      if (d.has13) snprintf(out, n, "fecha %02u/%02u/%u", d.c13.day, d.c13.month, d.c13.year);
      else snprintf(out, n, "fecha ?");
      break;
    case WriteField::MESSAGE: snprintf(out, n, "mensaje '%s'", d.has12 ? d.c12.message : "?"); break;
    case WriteField::LONG_TAG: {
      char u[70];
      latin1_to_utf8(d.has20 ? d.c20.long_tag : "", u, sizeof u);
      snprintf(out, n, "TAG largo '%s'", u);
      break;
    }
    case WriteField::FINAL_ASSEMBLY:
      if (d.has16) snprintf(out, n, "ensamble %lu", (unsigned long)d.final_assembly);
      else snprintf(out, n, "ensamble ?");
      break;
    case WriteField::RANGE: case WriteField::URV_NOW: case WriteField::LRV_NOW: case WriteField::UNITS:
      if (d.has15) snprintf(out, n, "rango %.7g .. %.7g %s", d.c15.lrv, d.c15.urv, unit_or_num(d.c15.range_units, ub, sizeof ub));
      else snprintf(out, n, "rango ?");
      break;
    case WriteField::DAMPING:
      if (d.has15) snprintf(out, n, "amortiguamiento %.3g s", d.c15.damping_s); else snprintf(out, n, "amortiguamiento ?");
      break;
    case WriteField::TRANSFER_FN:
      if (d.has15) snprintf(out, n, "funcion %s", text_or(hart::transfer_function_text(d.c15.transfer_fn), "?"));
      else snprintf(out, n, "funcion ?");
      break;
    case WriteField::ZERO: {
      float pv = 0; uint8_t u = 0; uint32_t t = 0;
      if (d.pv(pv, u, t)) snprintf(out, n, "PV %.7g %s", pv, unit_or_num(u, ub, sizeof ub));
      else snprintf(out, n, "PV ?");
      break;
    }
    default: snprintf(out, n, "?"); break;
  }
}

// Arma la petición con los req_*() del núcleo. Los comandos que reescriben varios campos
// juntos (cmd 18: TAG + descriptor + fecha; cmd 35: unidades + URV + LRV) conservan lo leído.
bool WriteService::build_(const DeviceInfo& d, WriteField f, const char* v, hart::WriteRequest& q, char* before,
                          char* after, char* why, size_t n) {
  describe_(d, f, before, 128);
  char s[40], ub[16];
  float x = 0;
  uint32_t u32 = 0;
  uint8_t code = 0;
  switch (f) {
    case WriteField::TAG:
    case WriteField::DESCRIPTOR:
    case WriteField::DATE: {
      if (!d.has13) { snprintf(why, n, "falta leer TAG/descriptor/fecha (cmd 13): lee el equipo ('info')"); return false; }
      const char* tag = d.c13.tag;
      const char* desc = d.c13.descriptor;
      unsigned dd = d.c13.day, mm = d.c13.month, yy = d.c13.year;
      char clean[17];
      if (f == WriteField::TAG) {
        if (!hart::sanitize_packed(v, clean, 8)) { snprintf(why, n, "el TAG es de hasta 8 caracteres (mayusculas, numeros y - / . , sin enie: se cambian acentos)"); return false; }
        tag = v;
        snprintf(after, 128, "TAG '%s'", clean);
      } else if (f == WriteField::DESCRIPTOR) {
        if (!hart::sanitize_packed(v, clean, 16)) { snprintf(why, n, "el descriptor es de hasta 16 caracteres"); return false; }
        desc = v;
        snprintf(after, 128, "descriptor '%s'", clean);
      } else {
        if (sscanf(v, "%u/%u/%u", &dd, &mm, &yy) != 3) { snprintf(why, n, "la fecha va como dd/mm/aaaa (p. ej. 24/11/2026)"); return false; }
        snprintf(after, 128, "fecha %02u/%02u/%u", dd, mm, yy);
      }
      if (dd > 255 || mm > 255 || yy > 65535 ||
          !hart::req_write_tag_desc_date(tag, desc, (uint8_t)dd, (uint8_t)mm, (uint16_t)yy, q)) {
        snprintf(why, n, "datos invalidos (fecha de 1900 a 2155, dia 1-31, mes 1-12)");
        return false;
      }
      return true;
    }
    case WriteField::MESSAGE: {
      char clean[33];
      if (!hart::sanitize_packed(v, clean, 32) || !hart::req_write_message(v, q)) {
        snprintf(why, n, "el mensaje es de hasta 32 caracteres (mayusculas; se cambian acentos)");
        return false;
      }
      snprintf(after, 128, "mensaje '%s'", clean);
      return true;
    }
    case WriteField::LONG_TAG:
      if (d.c0.hart_revision < 6) { snprintf(why, n, "el TAG largo (cmd 22) es de HART 6 o mayor; este equipo es HART %u", d.c0.hart_revision); return false; }
      if (!hart::req_write_long_tag(v, q)) { snprintf(why, n, "el TAG largo es de hasta 32 caracteres ISO Latin-1"); return false; }
      snprintf(after, 128, "TAG largo '%s'", v);
      return true;
    case WriteField::FINAL_ASSEMBLY:
      if (!parse_u32_s(v, 0xFFFFFFu, u32) || !hart::req_write_final_assembly(u32, q)) {
        snprintf(why, n, "el numero de ensamble va de 0 a 16777215");
        return false;
      }
      snprintf(after, 128, "ensamble %lu", (unsigned long)u32);
      return true;
    case WriteField::RANGE: {
      if (!d.has15) { snprintf(why, n, "falta leer el rango (cmd 15): lee el equipo ('info')"); return false; }
      char a[24] = "", b[24] = "", c[24] = "";
      int k = sscanf(v, "%23s %23s %23s", a, b, c);
      float lrv = 0, urv = 0;
      if (k < 2 || !parse_float_s(a, lrv) || !parse_float_s(b, urv)) {
        snprintf(why, n, "el rango va como: <LRV> <URV> [unidades]   (p. ej. 0 600 kPa)");
        return false;
      }
      code = d.c15.range_units;
      if (k == 3 && !unit_code_from_text(c, code)) { snprintf(why, n, "no conozco las unidades '%s' (p. ej. kPa, bar, psi, inH2O@68F, degC, %%)", c); return false; }
      if (!hart::req_write_range(code, urv, lrv, q)) { snprintf(why, n, "rango invalido: LRV y URV deben ser distintos"); return false; }
      snprintf(after, 128, "rango %.7g .. %.7g %s", lrv, urv, unit_or_num(code, ub, sizeof ub));
      return true;
    }
    case WriteField::URV_NOW:
    case WriteField::LRV_NOW: {
      hart::req_no_data(f == WriteField::URV_NOW ? 36 : 37, q);
      float pv = 0; uint8_t pu = 0; uint32_t t = 0;
      bool have = d.pv(pv, pu, t);
      if (have) snprintf(s, sizeof s, "%.7g %s", pv, unit_or_num(pu, ub, sizeof ub));
      snprintf(after, 128, "%s = proceso aplicado ahora%s%s%s", f == WriteField::URV_NOW ? "URV" : "LRV",
               have ? " (PV ~" : "", have ? s : "", have ? ")" : "");
      return true;
    }
    case WriteField::UNITS:
      if (!unit_code_from_text(v, code) || !hart::req_write_pv_units(code, q)) {
        snprintf(why, n, "no conozco las unidades '%s' (p. ej. kPa, bar, psi, inH2O@68F, degC, %%)", v);
        return false;
      }
      snprintf(after, 128, "unidades %s", unit_or_num(code, ub, sizeof ub));
      return true;
    case WriteField::DAMPING:
      if (!parse_float_s(v, x) || !hart::req_write_damping(x, q)) { snprintf(why, n, "el amortiguamiento va en segundos, de 0 a 3600"); return false; }
      snprintf(after, 128, "amortiguamiento %.3g s", x);
      return true;
    case WriteField::TRANSFER_FN:
      if (str_eq(v, "lineal") || str_eq(v, "0")) code = 0;
      else if (str_eq(v, "raiz") || str_eq(v, "1")) code = 1;
      else { snprintf(why, n, "la funcion de transferencia es 'lineal' o 'raiz' (raiz cuadrada)"); return false; }
      hart::req_write_transfer_fn(code, q);
      snprintf(after, 128, "funcion %s", text_or(hart::transfer_function_text(code), "?"));
      return true;
    case WriteField::ZERO:
      hart::req_no_data(43, q);
      snprintf(after, 128, "PV = 0 con el proceso aplicado ahora (ajuste de cero)");
      return true;
    default:
      break;
  }
  snprintf(why, n, "campo no soportado");
  return false;
}

uint8_t WriteService::reread_cmd_(WriteField f) const {
  switch (f) {
    case WriteField::TAG: case WriteField::DESCRIPTOR: case WriteField::DATE: return 13;
    case WriteField::MESSAGE: return 12;
    case WriteField::LONG_TAG: return 20;
    case WriteField::FINAL_ASSEMBLY: return 16;
    case WriteField::ZERO: return 1;
    default: return 15;
  }
}

static bool near_rel(float a, float b) { return fabsf(a - b) <= fmaxf(1e-4f, 1e-3f * fmaxf(fabsf(a), fabsf(b))); }

// ¿Lo releído es lo que se pidió?
bool WriteService::verify_(const DeviceInfo& d) const {
  const hart::WriteRequest& q = out_;
  char t[33];
  switch (res_.field) {
    case WriteField::TAG: case WriteField::DESCRIPTOR: case WriteField::DATE: {
      if (!d.has13) return false;
      hart::unpack_ascii(q.data, 6, t); hart::rtrim(t);
      if (strcmp(t, d.c13.tag) != 0) return false;
      char ds[17];
      hart::unpack_ascii(q.data + 6, 12, ds); hart::rtrim(ds);
      return strcmp(ds, d.c13.descriptor) == 0 && q.data[18] == d.c13.day && q.data[19] == d.c13.month &&
             (unsigned)q.data[20] + 1900u == d.c13.year;
    }
    case WriteField::MESSAGE:
      hart::unpack_ascii(q.data, 24, t); hart::rtrim(t);
      return d.has12 && strcmp(t, d.c12.message) == 0;
    case WriteField::LONG_TAG:
      return d.has20 && memcmp(q.data, d.c20.long_tag, strnlen((const char*)q.data, 32)) == 0 &&
             d.c20.long_tag[strnlen((const char*)q.data, 32)] == '\0';
    case WriteField::FINAL_ASSEMBLY:
      return d.has16 && d.final_assembly == hart::be_u24(q.data);
    case WriteField::RANGE:
      return d.has15 && d.c15.range_units == q.data[0] && near_rel(d.c15.urv, hart::be_float(q.data + 1)) &&
             near_rel(d.c15.lrv, hart::be_float(q.data + 5));
    case WriteField::UNITS: return d.has15 && d.c15.range_units == q.data[0];
    case WriteField::DAMPING: return d.has15 && near_rel(d.c15.damping_s, hart::be_float(q.data));
    case WriteField::TRANSFER_FN: return d.has15 && d.c15.transfer_fn == q.data[0];
    default: return true;   // 36, 37, 43: el valor nuevo lo decide el proceso; se muestra lo releído
  }
}

// ---------------------------------------------------------------- operaciones
bool WriteService::prepare(uint8_t poll, WriteField f, const char* value, bool bypass, hart::GuardResult& g, char* why,
                           size_t n) {
  now_ = app_.now_ms();
  app_.note_activity();
  g = hart::GuardResult::BAD_ARGUMENT;
  bool ok = false;
  hart::WriteRequest q;
  char before[128], after[128];
  uint16_t token = 0;
  hart::GuardContext c;
  const DeviceInfo* d = cache_.get(poll);
  if (busy()) {
    snprintf(why, n, "hay una escritura en camino: espera su resultado");
  } else if (m_.listen_only()) {
    snprintf(why, n, "modo escucha activo: la placa no transmite (apaga la escucha)");
  } else if (!d) {
    g = hart::GuardResult::NOT_IDENTIFIED;
    snprintf(why, n, "no hay equipo conocido en la direccion %u: escanea primero", poll);
  } else if (!d->info_done || !d->has15) {
    g = hart::GuardResult::NOT_IDENTIFIED;
    snprintf(why, n, "%s (en la CLI: 'info %u'; en la pagina: abre el equipo)", hart::guard_text(g), poll);
  } else if (build_(*d, f, value ? value : "", q, before, after, why, n)) {
    c = ctx_(d, bypass);
    g = session_.prepare(q, c, now_, token);
    if (g == hart::GuardResult::OK) ok = true;
    else if (g == hart::GuardResult::NEEDS_LOOP_ACK)
      snprintf(why, n, "%s (CLI: agrega 'bypass' al final; pagina: marca la casilla)", hart::guard_text(g));
    else snprintf(why, n, "%s", hart::guard_text(g));
  }
  if (!ok) {
    if (state_ == State::PENDING && !session_.pending()) state_ = State::IDLE;   // WriteSession la descartó
    con_.printf("[escritura] no se preparo (dir %u, %s): %s\n", poll, write_field_name(f), why);
    return false;
  }
  pend_ = Pending();
  pend_.poll = poll;
  pend_.field = f;
  pend_.req = q;
  pend_.bypass = bypass;
  pend_.token = token;
  pend_.t0 = now_;
  pend_.device_id = d->c0.device_id;
  snprintf(pend_.tag, sizeof pend_.tag, "%s", d->has13 ? d->c13.tag : "");
  snprintf(pend_.before, sizeof pend_.before, "%s", before);
  snprintf(pend_.after, sizeof pend_.after, "%s", after);
  state_ = State::PENDING;
  expired_said_ = false;
  hart::WriteRisk risk = hart::write_risk(q.cmd);
  con_.printf("[escritura] preparada para dir %u '%s' (ID %06lX): cmd %u (%s): %s -> %s. Riesgo: %s%s. "
              "Confirma con 'confirmar %u' antes de %lu s (o 'cancelar')\n",
              poll, pend_.tag, (unsigned long)pend_.device_id, q.cmd, text_or(hart::write_command_name(q.cmd), "?"),
              before, after, risk_text(risk),
              (c.loop_mode == hart::LoopMode::LAZO && risk >= hart::WriteRisk::CONFIG) ? "; LAZO: bypass confirmado" : "",
              token, (unsigned long)(hart::WriteSession::kTimeoutMs / 1000u));
  return true;
}

bool WriteService::commit(uint16_t token, hart::GuardResult& g, char* why, size_t n) {
  now_ = app_.now_ms();
  app_.note_activity();
  g = hart::GuardResult::NO_PENDING;
  bool ok = false;
  if (busy()) {
    snprintf(why, n, "hay una escritura en camino: espera su resultado");
  } else if (state_ != State::PENDING) {
    snprintf(why, n, "%s", hart::guard_text(g));
  } else if (m_.listen_only()) {
    g = hart::GuardResult::BAD_ARGUMENT;
    snprintf(why, n, "modo escucha activo: la placa no transmite (apaga la escucha)");
  } else if (!svc_.yield_for_write()) {
    g = hart::GuardResult::BAD_ARGUMENT;
    snprintf(why, n, "hay una operacion HART en curso (%s): espera a que termine y confirma otra vez", svc_.op_name());
  } else {
    const DeviceInfo* d = cache_.get(pend_.poll);
    hart::GuardContext c = ctx_(d, pend_.bypass);   // el contexto de AHORA (DIP, equipo, modo)
    g = session_.commit(token, c, now_, out_);
    if (g == hart::GuardResult::OK) ok = true;
    else snprintf(why, n, "%s", hart::guard_text(g));
  }
  if (!ok) {
    if (state_ == State::PENDING && !session_.pending()) state_ = State::IDLE;
    con_.printf("[escritura] no se envio: %s\n", why);
    return false;
  }
  res_ = Result();
  res_.valid = true;
  res_.seq = ++seq_;
  res_.poll = pend_.poll;
  res_.cmd = out_.cmd;
  res_.field = pend_.field;
  memcpy(res_.tag, pend_.tag, sizeof res_.tag);
  memcpy(res_.before, pend_.before, sizeof res_.before);
  memcpy(res_.after, pend_.after, sizeof res_.after);
  m_.reserve_(true);                                 // nadie más usa el maestro
  state_ = State::WAIT_BUS;
  t_state_ = now_;
  con_.printf("[escritura] confirmada: enviando cmd %u a dir %u '%s'\n", out_.cmd, pend_.poll, pend_.tag);
  return true;
}

bool WriteService::cancel() {
  if (state_ != State::PENDING) return false;
  session_.cancel();
  state_ = State::IDLE;
  con_.write("[escritura] cancelada: no se envio nada\n");
  return true;
}

uint32_t WriteService::pending_left_ms() const {
  if (state_ != State::PENDING) return 0;
  uint32_t used = now_ - pend_.t0;
  return used >= hart::WriteSession::kTimeoutMs ? 0 : hart::WriteSession::kTimeoutMs - used;
}

void WriteService::release_() {
  m_.clear();
  m_.reserve_(false);
}

void WriteService::finish_(const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(res_.text, sizeof res_.text, fmt, ap);
  va_end(ap);
  release_();
  state_ = State::DONE;
  con_.printf("[escritura] dir %u '%s' cmd %u: %s\n", res_.poll, res_.tag, res_.cmd, res_.text);
}

void WriteService::tick(uint32_t now) {
  now_ = now;
  switch (state_) {
    case State::IDLE:
    case State::DONE:
      return;
    case State::PENDING:
      // Venció: se avisa una vez; queda pendiente para que 'confirmar' diga que expiró
      // (WriteSession::commit() la rechaza con EXPIRED y la descarta)
      if (pending_left_ms() == 0 && !expired_said_) {
        expired_said_ = true;
        con_.printf("[escritura] %s\n", hart::guard_text(hart::GuardResult::EXPIRED));
      }
      return;
    case State::WAIT_BUS: {
      if (m_.listen_only()) { finish_("NO se envio: se activo el modo escucha"); return; }
      if (!svc_.idle() || m_.busy()) {
        if ((uint32_t)(now - t_state_) > 3000u) finish_("NO se envio: el maestro siguio ocupado");
        return;
      }
      m_.clear();
      const DeviceInfo* d = cache_.get(res_.poll);
      if (!d) { finish_("NO se envio: el equipo ya no esta en la lista"); return; }
      if (!m_.request_write_(d->long_addr, out_)) { finish_("NO se envio: el maestro no acepto la trama"); return; }
      res_.sent = true;
      state_ = State::SENDING;
      return;
    }
    case State::SENDING: {
      if (!m_.done()) return;
      HartMaster::Result r = m_.result();
      const hart::Frame& f = m_.response();
      if (r == HartMaster::Result::OK) {
        res_.answered = true;
        res_.rc = f.response_code();
        res_.cls = hart::classify_rc(out_.cmd, res_.rc);
        res_.echo_ok = (res_.cls == hart::RcClass::OK || res_.cls == hart::RcClass::WARNING) &&
                       hart::echo_matches(out_, f.payload(), f.payload_len());
        res_.ok = (res_.cls == hart::RcClass::OK && res_.echo_ok) || res_.cls == hart::RcClass::WARNING;
      } else {
        res_.answered = false;
        snprintf(fail_, sizeof fail_, "%s (%u intentos)", master_result_text(r), m_.attempts());
      }
      // Se relee SIEMPRE (también si falló): así se sabe en qué quedó el equipo
      m_.clear();
      const DeviceInfo* d = cache_.get(res_.poll);
      if (!d || !m_.request_reserved_read_(d->long_addr, reread_cmd_(res_.field))) {
        finish_("%s; no se pudo releer", res_.answered ? hart::write_rc_text(out_.cmd, res_.rc) : fail_);
        return;
      }
      state_ = State::REREAD;
      return;
    }
    case State::REREAD: {
      if (!m_.done()) return;
      uint8_t cmd = reread_cmd_(res_.field);
      bool got = m_.result() == HartMaster::Result::OK && svc_.store_response(res_.poll, cmd, m_.response());
      const DeviceInfo* d = cache_.get(res_.poll);
      if (got && d) {
        describe_(*d, res_.field, res_.reread, sizeof res_.reread);
        res_.verified = verify_(*d);
      } else {
        snprintf(res_.reread, sizeof res_.reread, "no se pudo releer (%s)", master_result_text(m_.result()));
      }
      const char* rc_txt = res_.answered ? hart::write_rc_text(out_.cmd, res_.rc) : fail_;
      char head[160];
      if (!res_.answered) {
        snprintf(head, sizeof head, "SIN RESPUESTA a la escritura (%s): revisa lo releido", rc_txt);
      } else if (res_.cls == hart::RcClass::OK) {
        snprintf(head, sizeof head, "OK%s", res_.echo_ok ? " (eco correcto)" : " PERO el eco no coincide con lo enviado");
        if (!res_.echo_ok) res_.ok = false;
      } else if (res_.cls == hart::RcClass::WARNING) {
        snprintf(head, sizeof head, "AVISO rc %u: %s", res_.rc, rc_txt);
      } else {
        snprintf(head, sizeof head, "NO se escribio: rc %u: %s", res_.rc, rc_txt);
      }
      bool check = res_.ok && res_.cls == hart::RcClass::OK;
      if (check && !res_.verified) res_.ok = false;
      finish_("%s. Antes: %s. Releido: %s%s", head, res_.before, res_.reread,
              !check ? "" : (res_.verified ? " (coincide)" : " (NO COINCIDE con lo pedido)"));
      return;
    }
  }
}

// ------------------------------------------------------------------ CLI
void WriteService::register_commands(Cli& cli) {
  cli.add("wr", "wr <dir> <campo> <valor> [bypass]",
          "prepara una ESCRITURA (pide 'confirmar'): tag descriptor fecha mensaje tag_largo ensamble", cmd_wr_, this);
  cli.add("wr", "  ... rango <LRV> <URV> [unid]", "urv_actual lrv_actual unidades amortiguamiento funcion cero", nullptr,
          nullptr);
  cli.add("confirmar", "confirmar <codigo>", "envia la escritura preparada (antes de 30 s)", cmd_confirm_, this);
  cli.add("cancelar", "cancelar", "descarta la escritura preparada", cmd_cancel_, this);
}

void WriteService::cmd_wr_(void* ctx, int argc, char** argv) {
  WriteService& w = *static_cast<WriteService*>(ctx);
  uint32_t poll = 0;
  WriteField f = WriteField::TAG;
  if (argc < 3 || !parse_u32_s(argv[1], 63, poll) || !write_field_parse(argv[2], f)) {
    w.con_.write("uso: wr <dir> <campo> <valor> [bypass]   campos: tag descriptor fecha mensaje tag_largo ensamble "
                 "rango urv_actual lrv_actual unidades amortiguamiento funcion cero\n");
    return;
  }
  int last = argc - 1;
  bool bypass = argc > 3 && str_eq(argv[last], "bypass");
  if (bypass) last--;
  char val[96];
  size_t k = 0;
  for (int i = 3; i <= last; i++) {
    for (const char* p = argv[i]; *p && k + 2 < sizeof val; p++) val[k++] = *p;
    if (i < last && k + 2 < sizeof val) val[k++] = ' ';
  }
  val[k] = '\0';
  bool needs_value = f != WriteField::URV_NOW && f != WriteField::LRV_NOW && f != WriteField::ZERO;
  if (needs_value && !k) { w.con_.printf("falta el valor: wr %u %s <valor>\n", (unsigned)poll, argv[2]); return; }
  hart::GuardResult g;
  char why[240];
  w.prepare((uint8_t)poll, f, val, bypass, g, why, sizeof why);   // el resultado ya queda en la bitácora
}

void WriteService::cmd_confirm_(void* ctx, int argc, char** argv) {
  WriteService& w = *static_cast<WriteService*>(ctx);
  uint32_t t = 0;
  if (argc < 2 || !parse_u32_s(argv[1], 65535, t)) { w.con_.write("uso: confirmar <codigo>   (el que dio 'wr')\n"); return; }
  hart::GuardResult g;
  char why[240];
  w.commit((uint16_t)t, g, why, sizeof why);                      // el resultado ya queda en la bitácora
}

void WriteService::cmd_cancel_(void* ctx, int argc, char** argv) {
  (void)argc; (void)argv;
  WriteService& w = *static_cast<WriteService*>(ctx);
  if (!w.cancel()) w.con_.write("[escritura] no hay escritura pendiente\n");
}

}  // namespace app

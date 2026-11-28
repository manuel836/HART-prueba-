// api.cpp — ver api.h
#include "api.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "ui_page.h"
#include "write_service.h"

namespace app {

const char* Api::page() { return UI_PAGE_HTML; }
size_t Api::page_len() { return sizeof(UI_PAGE_HTML) - 1; }

// ------------------------------------------------------------------- textos
const char* loop_event_code(hart::LoopEvent e) {
  switch (e) {
    case hart::LoopEvent::NONE: return "NONE";
    case hart::LoopEvent::POWER_ON: return "POWER_ON";
    case hart::LoopEvent::POWER_OFF: return "POWER_OFF";
    case hart::LoopEvent::LIVE_LOOP_DETECTED: return "LIVE_LOOP_DETECTED";
    case hart::LoopEvent::NO_SUPPLY_OR_NOT_ARMED: return "NO_SUPPLY_OR_NOT_ARMED";
    case hart::LoopEvent::OVERCURRENT: return "OVERCURRENT";
    case hart::LoopEvent::LOW_TERMINAL_VOLTAGE: return "LOW_TERMINAL_VOLTAGE";
    case hart::LoopEvent::OPEN_CIRCUIT: return "OPEN_CIRCUIT";
    case hart::LoopEvent::MEAS_FAIL: return "MEAS_FAIL";
    case hart::LoopEvent::ACTIVE_SOURCE_DETECTED: return "ACTIVE_SOURCE_DETECTED";
  }
  return "?";
}

const char* loop_event_level(hart::LoopEvent e) {
  switch (e) {
    case hart::LoopEvent::NONE:
    case hart::LoopEvent::POWER_OFF: return "info";
    case hart::LoopEvent::POWER_ON: return "ok";
    case hart::LoopEvent::LOW_TERMINAL_VOLTAGE:
    case hart::LoopEvent::OPEN_CIRCUIT: return "aviso";
    default: return "error";
  }
}

static const char* text_or(const char* t, const char* def) { return t ? t : def; }

static void type_text(char* out, size_t n, const hart::Cmd0& c) {
  if (c.hart_revision >= 7) snprintf(out, n, "0x%04X", c.expanded_device_type);
  else snprintf(out, n, "0x%02X", c.device_type());
}

static void id_text(char* out, size_t n, uint32_t id) { snprintf(out, n, "0x%06lX", (unsigned long)(id & 0xFFFFFFu)); }

static bool get_or_head(const char* m) { return strcmp(m, "GET") == 0 || strcmp(m, "HEAD") == 0; }

// --------------------------------------------------------------- despacho
void Api::handle(const HttpRequest& q, HttpResponse& r) {
  r = HttpResponse();
  const char* m = q.method ? q.method : "GET";
  const char* p = q.path ? q.path : "/";
  bool get = get_or_head(m), post = strcmp(m, "POST") == 0;
  auto only = [&](bool ok, const char* allow) {
    if (ok) return true;
    error_(r, 405, "metodo %s no permitido en %s (usa %s)", m, p, allow);
    r.allow = allow;
    return false;
  };

  if (strcmp(p, "/") == 0 || strcmp(p, "/index.html") == 0) {
    if (!only(get, "GET")) return;
    r.content_type = "text/html; charset=utf-8";
    r.data = page();
    r.len = page_len();
    return;
  }
  if (strncmp(p, "/api/", 5) != 0) { error_(r, 404, "no existe: %s", p); return; }
  const char* a = p + 5;
  // La página sigue abierta: si pidió corriente fija y deja de preguntar, la placa sale sola
  if (WriteService* w = app_.writer()) w->web_alive(app_.now_ms());
  JsonOut j(buf_, cap_);
  if (strcmp(a, "state") == 0) {
    if (!only(get, "GET")) return;
    state_(j);
    finish_json_(j, r);
  } else if (strcmp(a, "meas") == 0) {
    if (!only(get, "GET")) return;
    j.begin_obj().key("t").integer((long)app_.now_ms());
    meas_(j);
    loop_obj_(j);
    j.end_obj();
    finish_json_(j, r);
  } else if (strcmp(a, "power") == 0) {
    if (only(post, "POST")) power_(q, r);
  } else if (strcmp(a, "scan") == 0) {
    if (post) { scan_post_(q, r); return; }
    if (!only(get, "GET, POST")) return;
    j.begin_obj();
    hart_obj_(j);
    j.end_obj();
    finish_json_(j, r);
  } else if (strcmp(a, "device") == 0) {
    if (only(get, "GET")) device_(q, r);
  } else if (strcmp(a, "pv") == 0) {
    if (only(get, "GET")) pv_(q, r);
  } else if (strcmp(a, "sniff") == 0) {
    if (post) { sniff_post_(q, r); return; }
    if (only(get, "GET, POST")) log_get_(q, r, frames_, "tramas");
  } else if (strcmp(a, "log") == 0) {
    if (!only(get, "GET")) return;
    char f[8] = "";
    if (q.query && strstr(q.query, "fmt=") && query_get(q.query, "fmt", f, sizeof f) && strcmp(f, "txt") == 0) log_txt_(r);
    else log_get_(q, r, messages_, "lineas");
  } else if (strcmp(a, "settings") == 0) {
    if (post) { settings_post_(q, r); return; }
    if (!only(get, "GET, POST")) return;
    j.begin_obj();
    settings_obj_(j);
    j.end_obj();
    finish_json_(j, r);
  } else if (strcmp(a, "settings/fabrica") == 0) {
    if (!only(post, "POST")) return;
    bool ok = app_.factory_settings();
    j.begin_obj().key("guardado").boolean(ok);
    settings_obj_(j);
    j.end_obj();
    finish_json_(j, r);
  } else if (strcmp(a, "cal") == 0) {
    if (post) { cal_post_(q, r); return; }
    if (!only(get, "GET, POST")) return;
    j.begin_obj();
    cal_obj_(j);
    j.end_obj();
    finish_json_(j, r);
  } else if (strcmp(a, "write") == 0) {
    if (!only(get, "GET")) return;
    j.begin_obj();
    write_obj_(j);
    j.end_obj();
    finish_json_(j, r);
  } else if (strcmp(a, "write/prepare") == 0) {
    if (only(post, "POST")) write_prepare_(q, r);
  } else if (strcmp(a, "write/commit") == 0) {
    if (only(post, "POST")) write_commit_(q, r);
  } else if (strcmp(a, "write/cancel") == 0) {
    if (!only(post, "POST")) return;
    WriteService* w = app_.writer();
    if (!w || !w->cancel()) { error_(r, 409, "no hay escritura pendiente"); return; }
    j.begin_obj();
    write_obj_(j);
    j.end_obj();
    finish_json_(j, r);
  } else if (strcmp(a, "write/salir") == 0) {
    // También lo manda la página con navigator.sendBeacon() al cerrarse u ocultarse
    if (!only(post, "POST")) return;
    WriteService* w = app_.writer();
    char why[60] = "";
    if (!body_get_text(q.body, "motivo", why, sizeof why) || !why[0]) snprintf(why, sizeof why, "pedido desde la pagina");
    if (!w || !w->request_exit(why)) { error_(r, 409, "ningun equipo esta en corriente fija"); return; }
    j.begin_obj();
    write_obj_(j);
    j.end_obj();
    finish_json_(j, r);
  } else if (strcmp(a, "write/medido") == 0) {
    if (!only(post, "POST")) return;
    WriteService* w = app_.writer();
    float ma = 0;
    char why[160];
    if (!body_get_float(q.body, "ma", ma)) { error_(r, 400, "falta \"ma\" (lo que marca tu multimetro)"); return; }
    if (!w || !w->reading(ma, why, sizeof why)) { error_(r, 409, "%s", w ? why : "esta placa no tiene la escritura conectada"); return; }
    j.begin_obj();
    write_obj_(j);
    j.end_obj();
    finish_json_(j, r);
  } else if (strcmp(a, "level") == 0) {
    if (post) { level_post_(q, r); return; }
    if (!only(get, "GET, POST")) return;
    j.begin_obj();
    level_obj_(j);
    j.end_obj();
    finish_json_(j, r);
  } else if (strcmp(a, "stats") == 0) {
    if (only(get, "GET")) stats_(r);
  } else if (strcmp(a, "stop") == 0) {
    if (only(post, "POST")) stop_(r);
  } else if (strcmp(a, "export") == 0) {
    if (only(get, "GET")) export_(q, r);
  } else {
    error_(r, 404, "no existe: %s", p);
  }
}

void Api::finish_json_(JsonOut& j, HttpResponse& r, int status) {
  if (!j.ok()) {
    error_(r, 500, "la respuesta no cabe en el bufer de la API (%u bytes)", (unsigned)cap_);
    return;
  }
  r.status = status;
  r.content_type = "application/json; charset=utf-8";
  r.data = buf_;
  r.len = j.len();
}

void Api::error_(HttpResponse& r, int status, const char* fmt, ...) {
  char t[240];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(t, sizeof t, fmt, ap);
  va_end(ap);
  JsonOut j(buf_, cap_);
  j.begin_obj().key("error").str(t).end_obj();
  r.status = status;
  r.content_type = "application/json; charset=utf-8";
  r.filename = nullptr;
  r.data = buf_;
  r.len = j.len();
}

// ------------------------------------------------------------ estado general
void Api::meas_(JsonOut& j) {
  hart::LoopMeasurement m;
  bool ok = app_.meas().get(m);
  j.key("meas").begin_obj().key("ok").boolean(ok);
  if (ok) j.key("ma").num(m.loop_ma, 3).key("v").num(m.terminal_v, 2);
  else j.key("ma").null().key("v").null();
  j.end_obj();
}

void Api::loop_obj_(JsonOut& j) {
  const hart::LoopPower& lp = app_.loop();
  const App::LoopEventRecord& e = app_.last_loop_event();
  j.key("lazo").begin_obj()
      .key("modo").str(lp.powered() ? "ALIMENTAR" : "LAZO")
      .key("k1").boolean(app_.relay_commanded())
      .key("verificando").boolean(lp.settling())
      .key("apagado_auto_s").integer((long)(app_.auto_off_remaining_ms() / 1000u));
  j.key("evento");
  if (e.seq == 0) {
    j.null();
  } else {
    j.begin_obj()
        .key("seq").integer((long)e.seq)
        .key("t").integer((long)e.t)
        .key("codigo").str(loop_event_code(e.ev))
        .key("nivel").str(loop_event_level(e.ev))
        .key("texto").str(hart::loop_event_text(e.ev))
        .end_obj();
  }
  j.end_obj();
}

void Api::devices_arr_(JsonOut& j) {
  j.key("equipos").begin_arr();
  HartService* s = app_.hart();
  if (s) {
    const DeviceCache& c = s->cache();
    char id[16], ty[12];
    for (int poll = 0; poll < 64; poll++) {
      const DeviceInfo* d = c.get((uint8_t)poll);
      if (!d) continue;
      id_text(id, sizeof id, d->c0.device_id);
      type_text(ty, sizeof ty, d->c0);
      j.begin_obj()
          .key("dir").integer(poll)
          .key("tag").str(d->has13 ? d->c13.tag : "")
          .key("tag_largo").str_latin1(d->has20 ? d->c20.long_tag : "")
          .key("fabricante").str(text_or(hart::manufacturer_text(d->c0.manufacturer()), "?"))
          .key("fabricante_id").integer(d->c0.manufacturer())
          .key("tipo").str(ty)
          .key("id").str(id)
          .key("hart").integer(d->c0.hart_revision)
          .key("info").boolean(d->info_done)
          .end_obj();
    }
  }
  j.end_arr();
}

void Api::hart_obj_(JsonOut& j) {
  HartService* s = app_.hart();
  j.key("hart");
  if (!s) { j.null(); return; }
  uint8_t cur = 0, last = 0;
  bool sc = s->scanning(cur, last);
  j.begin_obj()
      .key("portadora").boolean(s->master().carrier())
      .key("escucha").boolean(s->sniffing())
      .key("op").str(s->op_name())
      .key("maestro").str(s->master().primary() ? "primario" : "secundario");
  j.key("nivel_mvpp");
  if (s->master().carrier() && app_.modem()) j.num(ModemTools::counts_to_mvpp(app_.modem()->carrier_amplitude()), 0);
  else j.null();
  j.key("scan").begin_obj().key("activo").boolean(sc).key("dir").integer(cur).key("hasta").integer(last).end_obj();
  j.key("mensaje").begin_obj().key("seq").integer((long)s->message_seq()).key("texto").str(s->last_message()).end_obj();
  j.key("en_vivo");
  if (s->live()) j.integer(s->current_poll());
  else j.null();
  devices_arr_(j);
  j.end_obj();
}

void Api::state_(JsonOut& j) {
  j.begin_obj()
      .key("t").integer((long)app_.now_ms())
      .key("version").str(HART_DIY_APP_VERSION)
      .key("nucleo").str(HART_CORE_VERSION);
  meas_(j);
  loop_obj_(j);
  WriteService* w = app_.writer();
  j.key("escritura").begin_obj()
      .key("dip").boolean(app_.write_switch_on())
      .key("compilada").boolean(HART_ALLOW_WRITES != 0)
      .key("disponible").boolean(w != nullptr && HART_ALLOW_WRITES != 0);
  j.key("estado");
  if (w) {
    j.str(write_state_name(w->state()));
  } else {
    j.null();
  }
  j.key("seq").integer(w ? (long)w->last().seq : 0L);
  // S5b: para el aviso de toda la página (un transmisor en corriente fija lo ve el DCS)
  j.key("fija");
  if (w && w->fixed().active)
    j.begin_obj().key("dir").integer(w->fixed().poll).key("tag").str(w->fixed().tag)
        .key("ma").num(w->fixed().ma, 3).key("saliendo").boolean(w->exiting()).end_obj();
  else
    j.null();
  j.key("operando").boolean(w && w->state() == WriteService::State::OPERATING);
  j.end_obj();
  hart_obj_(j);
  const hart::MeasCal& mc = app_.meas().cal();
  j.key("cal").begin_obj()
      .key("activa").boolean(app_.calibrating())
      .key("seq").integer((long)app_.cal_message_seq())
      .key("ma_de_fabrica").boolean(mc.ma_gain == 1.0f && mc.ma_offset == 0.0f)
      .end_obj();
  j.key("ajustes").begin_obj()
      .key("wifi_clave_de_fabrica").boolean(app_.settings().default_pass())
      .end_obj();
  j.key("log_seq").integer(messages_ ? (long)messages_->seq() : 0L);
  j.key("tramas_seq").integer(frames_ ? (long)frames_->seq() : 0L);
  j.end_obj();
}

// -------------------------------------------------------------------- modo
void Api::power_(const HttpRequest& q, HttpResponse& r) {
  bool on = false;
  if (!body_get_bool(q.body, "on", on)) { error_(r, 400, "falta {\"on\": true|false} en el cuerpo"); return; }
  App::ModeReply m = app_.request_mode(on);
  char txt[200];
  if (!m.accepted) snprintf(txt, sizeof txt, "%s", hart::loop_event_text(m.ev));
  else if (on && m.already) snprintf(txt, sizeof txt, "ya esta en modo ALIMENTAR (K1 cerrado)");
  else if (on) snprintf(txt, sizeof txt, "K1 cerrado: verificando el lazo (%u ms)...", (unsigned)app_.config().loop.settle_ms);
  else if (m.already) snprintf(txt, sizeof txt, "ya esta en modo LAZO (K1 abierto)");
  else snprintf(txt, sizeof txt, "%s", hart::loop_event_text(hart::LoopEvent::POWER_OFF));
  JsonOut j(buf_, cap_);
  j.begin_obj()
      .key("aceptado").boolean(m.accepted)
      .key("ya_estaba").boolean(m.already)
      .key("modo").str(app_.loop().powered() ? "ALIMENTAR" : "LAZO")
      .key("k1").boolean(app_.relay_commanded())
      .key("codigo").str(loop_event_code(m.ev))
      .key("nivel").str(m.accepted ? "ok" : "error")
      .key("texto").str(txt)
      .end_obj();
  finish_json_(j, r, m.accepted ? 200 : 409);
}

// --------------------------------------------------------------------- HART
bool Api::hart_can_start_(char* why, size_t n) const {
  HartService* s = app_.hart();
  if (!s) { snprintf(why, n, "esta placa no tiene el maestro HART conectado"); return false; }
  if (s->sniffing()) { snprintf(why, n, "modo escucha activo: la placa no transmite (apaga la escucha)"); return false; }
  const char* op = s->op_name();
  if (op[0] && strcmp(op, "live") != 0) { snprintf(why, n, "hay una operacion HART en curso (%s)", op); return false; }
  return true;
}

void Api::scan_post_(const HttpRequest& q, HttpResponse& r) {
  uint32_t mx = 0;
  if (strstr(q.body ? q.body : "", "\"max\"") && !body_get_uint(q.body, "max", 63, mx)) {
    error_(r, 400, "\"max\" debe ser una direccion de 0 a 63");
    return;
  }
  char why[120];
  if (!hart_can_start_(why, sizeof why)) { error_(r, 409, "%s", why); return; }
  if (!app_.hart()->start_scan((uint8_t)mx)) { error_(r, 409, "no se pudo empezar el barrido (mira los mensajes)"); return; }
  JsonOut j(buf_, cap_);
  j.begin_obj().key("ok").boolean(true).key("hasta").integer((long)mx).end_obj();
  finish_json_(j, r, 202);
}

bool Api::addr_arg_(const HttpRequest& q, HttpResponse& r, uint8_t& poll) {
  uint32_t v = 0;
  if (!query_get_uint(q.query, "addr", 63, v)) { error_(r, 400, "falta ?addr=N (direccion de sondeo 0..63)"); return false; }
  poll = (uint8_t)v;
  return true;
}

const DeviceInfo* Api::device_or_404_(uint8_t poll, HttpResponse& r) {
  HartService* s = app_.hart();
  const DeviceInfo* d = s ? s->cache().get(poll) : nullptr;
  if (!d) error_(r, 404, "no hay equipo conocido en la direccion %u: escanea primero", poll);
  return d;
}

void Api::device_obj_(JsonOut& j, const DeviceInfo& d) {
  const hart::Cmd0& c = d.c0;
  char id[16], ty[12], st[160];
  id_text(id, sizeof id, c.device_id);
  type_text(ty, sizeof ty, c);
  j.key("dir").integer(d.poll).key("info").boolean(d.info_done);
  j.key("identidad").begin_obj()
      .key("fabricante").str(text_or(hart::manufacturer_text(c.manufacturer()), "?"))
      .key("fabricante_id").integer(c.manufacturer())
      .key("tipo").str(ty)
      .key("id").str(id)
      .key("hart").integer(c.hart_revision)
      .key("rev_equipo").integer(c.device_revision)
      .key("rev_sw").integer(c.software_revision)
      .key("rev_hw").integer(c.hardware_revision)
      .key("preambulos").integer(c.min_preambles_m2s);
  j.key("contador_config");
  if (c.has_h6) j.integer(c.config_change_counter); else j.null();
  j.end_obj();
  j.key("tag").str(d.has13 ? d.c13.tag : "");
  j.key("tag_largo").str_latin1(d.has20 ? d.c20.long_tag : "");
  j.key("descriptor").str(d.has13 ? d.c13.descriptor : "");
  j.key("fecha");
  if (d.has13) {
    char f[16];
    snprintf(f, sizeof f, "%02u/%02u/%u", d.c13.day, d.c13.month, d.c13.year);
    j.str(f);
  } else {
    j.null();
  }
  j.key("mensaje").str(d.has12 ? d.c12.message : "");
  j.key("ensamble");
  if (d.has16) j.integer((long)d.final_assembly); else j.null();
  j.key("rango");
  if (d.has15) {
    const hart::Cmd15& k = d.c15;
    j.begin_obj()
        .key("lrv").num(k.lrv).key("urv").num(k.urv)
        .key("unidades").str(text_or(hart::unit_text(k.range_units), "?"))
        .key("amortiguamiento_s").num(k.damping_s)
        .key("funcion").str(text_or(hart::transfer_function_text(k.transfer_fn), "?"))
        .key("alarma").str(text_or(hart::alarm_selection_text(k.alarm_code), "?"))
        .key("proteccion").str(text_or(hart::write_protect_text(k.write_protect), "?"))
        .key("protegido").boolean(k.write_protect == 1)
        .end_obj();
  } else {
    j.null();
  }
  j.key("sensor");
  if (d.has14) {
    j.begin_obj()
        .key("serie").integer((long)d.c14.sensor_serial)
        .key("inferior").num(d.c14.lower_limit).key("superior").num(d.c14.upper_limit)
        .key("unidades").str(text_or(hart::unit_text(d.c14.units), "?"))
        .key("span_min").num(d.c14.min_span)
        .end_obj();
  } else {
    j.null();
  }
  hart::device_status_text(d.last_status, st, sizeof st);
  j.key("estado").begin_obj().key("byte").integer(d.last_status).key("texto").str(st).end_obj();
  j.key("estado_adicional");
  if (d.has48) {
    char hx[3 * sizeof d.st48 + 1];
    size_t k = 0;
    for (uint8_t i = 0; i < d.st48_len; i++) k += (size_t)snprintf(hx + k, sizeof hx - k, i ? " %02X" : "%02X", d.st48[i]);
    hx[k] = '\0';
    j.str(hx);
  } else {
    j.null();
  }
}

void Api::device_(const HttpRequest& q, HttpResponse& r) {
  uint8_t poll = 0;
  if (!addr_arg_(q, r, poll)) return;
  const DeviceInfo* d = device_or_404_(poll, r);
  if (!d) return;
  HartService& s = *app_.hart();
  bool reading = strcmp(s.op_name(), "info") == 0 && s.current_poll() == poll;
  // Falta algo de 'info' (TAG largo, rango, sensor, mensaje): se lee, como mucho cada 10 s
  uint32_t now = app_.now_ms();
  char why[120];
  if (!d->info_done && !reading && hart_can_start_(why, sizeof why) &&
      (!info_tried_[poll] || (uint32_t)(now - info_try_t_[poll]) >= 10000u)) {
    info_tried_[poll] = true;
    info_try_t_[poll] = now;
    reading = s.start_info(poll);
  }
  JsonOut j(buf_, cap_);
  j.begin_obj();
  device_obj_(j, *d);
  j.key("leyendo").boolean(reading);
  j.end_obj();
  finish_json_(j, r);
}

void Api::pv_(const HttpRequest& q, HttpResponse& r) {
  uint8_t poll = 0;
  if (!addr_arg_(q, r, poll)) return;
  const DeviceInfo* d = device_or_404_(poll, r);
  if (!d) return;
  HartService& s = *app_.hart();
  bool live = !s.sniffing() && s.start_live(poll) && s.live() && s.current_poll() == poll;
  uint32_t now = app_.now_ms();
  auto age = [&](uint32_t t) { return (long)(uint32_t)(now - t); };

  JsonOut j(buf_, cap_);
  j.begin_obj().key("dir").integer(poll).key("t").integer((long)now).key("en_vivo").boolean(live);
  const char* op = s.op_name();
  j.key("ocupado").str(live ? "" : (s.sniffing() ? "escucha" : op));
  float pv = 0;
  uint8_t pu = 0;
  uint32_t tpv = 0;
  j.key("pv");
  if (d->pv(pv, pu, tpv)) {
    j.begin_obj().key("valor").num(pv).key("unidades").str(text_or(hart::unit_text(pu), "?"))
        .key("codigo_unidades").integer(pu).key("edad_ms").integer(age(tpv)).end_obj();
  } else {
    j.null();
  }
  // corriente: la más reciente entre el cmd 3 y el cmd 2
  j.key("ma");
  bool use2 = d->has2 && (!d->has3 || (int32_t)(d->t2 - d->t3) > 0);
  if (d->has3 || d->has2) {
    j.begin_obj().key("valor").num(use2 ? d->c2.current_ma : d->c3.current_ma, 3)
        .key("edad_ms").integer(age(use2 ? d->t2 : d->t3)).end_obj();
  } else {
    j.null();
  }
  j.key("porcentaje");
  if (d->has2) j.begin_obj().key("valor").num(d->c2.percent, 2).key("edad_ms").integer(age(d->t2)).end_obj();
  else j.null();
  j.key("vars").begin_arr();
  if (d->has3) {
    static const char* const NAMES[4] = {"PV", "SV", "TV", "QV"};
    for (int i = 1; i < d->c3.n_vars && i < 4; i++) {
      j.begin_obj().key("nombre").str(NAMES[i]).key("valor").num(d->c3.value[i])
          .key("unidades").str(text_or(hart::unit_text(d->c3.units[i]), "?")).end_obj();
    }
  }
  j.end_arr();
  if (d->has3) j.key("vars_edad_ms").integer(age(d->t3));
  char st[160];
  hart::device_status_text(d->last_status, st, sizeof st);
  j.key("estado").begin_obj().key("byte").integer(d->last_status).key("texto").str(st).end_obj();
  j.key("rango");
  if (d->has15) {
    j.begin_obj().key("lrv").num(d->c15.lrv).key("urv").num(d->c15.urv)
        .key("unidades").str(text_or(hart::unit_text(d->c15.range_units), "?")).end_obj();
  } else {
    j.null();
  }
  // lectura en vivo
  const HartService::LiveStats& ls = s.live_stats();
  bool mine = ls.poll == poll && ls.reads > 0;
  j.key("lecturas_por_s").num(mine ? ls.rate_hz() : 0.0f, 2)
      .key("lecturas").integer(mine ? (long)ls.reads : 0L)
      .key("fallas_seguidas").integer(mine ? (long)ls.fails_in_row : 0L)
      .key("error").str(mine ? ls.last_error : "");
  // la corriente medida por la placa (shunt), comparable solo con un equipo en la dir 0
  hart::LoopMeasurement m;
  bool mok = app_.meas().get(m);
  const char* nota = "";
  bool comparable = false;
  if (!mok) nota = "sin medicion (ADS1115)";
  else if (fabsf(m.loop_ma) < 0.5f) nota = "en modo LAZO la corriente no pasa por el shunt de la placa";
  else if (poll != 0 || s.cache().count() > 1) nota = "multidrop: el lazo lleva la suma de todos los equipos";
  else comparable = true;
  j.key("medido").begin_obj();
  j.key("ma");
  if (mok) j.num(m.loop_ma, 3); else j.null();
  j.key("comparable").boolean(comparable).key("nota").str(nota).end_obj();
  j.end_obj();
  finish_json_(j, r);
}

void Api::sniff_post_(const HttpRequest& q, HttpResponse& r) {
  bool on = false;
  if (!body_get_bool(q.body, "on", on)) { error_(r, 400, "falta {\"on\": true|false} en el cuerpo"); return; }
  HartService* s = app_.hart();
  if (!s) { error_(r, 409, "esta placa no tiene el maestro HART conectado"); return; }
  app_.note_activity();
  if (s->sniffing() != on) s->set_sniff(on);
  JsonOut j(buf_, cap_);
  j.begin_obj().key("escucha").boolean(s->sniffing()).end_obj();
  finish_json_(j, r);
}

void Api::log_get_(const HttpRequest& q, HttpResponse& r, LineLog* log, const char* name) {
  uint32_t since = 0;
  if (q.query && strstr(q.query, "since=") && !query_get_uint(q.query, "since", 0xFFFFFFFFu, since)) {
    error_(r, 400, "?since= debe ser un numero de secuencia");
    return;
  }
  JsonOut j(buf_, cap_);
  j.begin_obj();
  if (strcmp(name, "tramas") == 0) j.key("escucha").boolean(app_.hart() && app_.hart()->sniffing());
  if (!log) {
    j.key("seq").integer(0).key("perdidas").integer(0).key(name).begin_arr().end_arr().end_obj();
    finish_json_(j, r);
    return;
  }
  uint32_t first = since + 1, oldest = log->oldest();
  uint32_t lost = (oldest && first < oldest) ? oldest - first : 0;
  if (first < oldest) first = oldest;
  // hasta MAX_LINES por respuesta (caben en el búfer aunque sean largas); "mas": pedir otra vez
  static const uint32_t MAX_LINES = 40;
  uint32_t last = log->seq();
  bool more = first && last >= first && last - first + 1 > MAX_LINES;
  if (more) last = first + MAX_LINES - 1;
  j.key("seq").integer((long)(more ? last : log->seq())).key("perdidas").integer((long)lost).key("mas").boolean(more);
  j.key(name).begin_arr();
  for (uint32_t k = first; k && k <= last; k++) {
    const LineLog::Line* l = log->get(k);
    if (!l) continue;
    j.begin_obj().key("seq").integer((long)l->seq).key("t").integer((long)l->t);
    if (strcmp(name, "tramas") == 0) j.key("eco").boolean(l->flags & 1);
    j.key("texto").str(l->text).end_obj();
  }
  j.end_arr().end_obj();
  finish_json_(j, r);
}

void Api::stats_(HttpResponse& r) {
  JsonOut j(buf_, cap_);
  j.begin_obj();
  HartService* s = app_.hart();
  j.key("maestro");
  if (s) {
    const HartMaster::Stats& t = s->master().stats();
    j.begin_obj()
        .key("rol").str(s->master().primary() ? "primario" : "secundario")
        .key("peticiones").integer((long)t.requests).key("ok").integer((long)t.ok)
        .key("ok_primera").integer((long)t.ok_first_try).key("intentos").integer((long)t.attempts)
        .key("reintentos").integer((long)t.retries).key("rechazadas").integer((long)t.refused)
        .key("sin_respuesta").integer((long)t.no_response).key("tramas_malas").integer((long)t.bad_frames)
        .key("error_com").integer((long)t.comm_errors).key("ocupado").integer((long)t.busy)
        .key("tramas_oidas").integer((long)t.frames_seen).key("eco_propio").integer((long)t.own_echoes)
        .key("otras").integer((long)t.other_frames).key("burst").integer((long)t.burst_frames)
        .end_obj();
    const HartService::LiveStats& ls = s->live_stats();
    j.key("en_vivo").begin_obj()
        .key("activo").boolean(s->live()).key("dir").integer(ls.poll)
        .key("lecturas").integer((long)ls.reads).key("ok").integer((long)ls.ok)
        .key("fallas_seguidas").integer((long)ls.fails_in_row)
        .key("pv_por_s").num(ls.rate_hz(), 2).key("error").str(ls.last_error)
        .end_obj();
  } else {
    j.null();
  }
  j.key("ads1115_fallas").integer((long)app_.meas().failures());
  j.end_obj();
  finish_json_(j, r);
}

void Api::stop_(HttpResponse& r) {
  HartService* s = app_.hart();
  bool had = s && s->busy();
  if (had) s->stop();
  JsonOut j(buf_, cap_);
  j.begin_obj().key("ok").boolean(true).key("habia_operacion").boolean(had).end_obj();
  finish_json_(j, r);
}

// ----------------------------------------------------------- bitácora (S4)
void Api::log_txt_(HttpResponse& r) {
  if (!messages_ || messages_->seq() == 0) { error_(r, 404, "la bitacora esta vacia"); return; }
  // de la más nueva a la más vieja: cuántas caben en el búfer (la descarga no se pagina)
  const size_t head = 400, per = 24;
  size_t room = cap_ > head ? cap_ - head : 0, used = 0;
  uint32_t first = messages_->seq();
  for (uint32_t k = messages_->seq(); k >= messages_->oldest() && k > 0; k--) {
    const LineLog::Line* l = messages_->get(k);
    if (!l) break;
    size_t need = strlen(l->text) + per;
    if (used + need > room) break;
    used += need;
    first = k;
  }
  size_t n = 0;
  auto put = [&](const char* fmt, ...) {
    if (n >= cap_) return;
    va_list ap;
    va_start(ap, fmt);
    int k = vsnprintf(buf_ + n, cap_ - n, fmt, ap);
    va_end(ap);
    if (k > 0) n += (size_t)k < cap_ - n ? (size_t)k : cap_ - n - 1;
  };
  put("Bitacora HART DIY %s (nucleo %s). t = segundos desde que arranco la placa.\r\n", HART_DIY_APP_VERSION,
      HART_CORE_VERSION);
  uint32_t omit = first - messages_->oldest();
  if (omit) put("(se omiten %lu lineas viejas: no caben en una descarga)\r\n", (unsigned long)omit);
  for (uint32_t k = first; k <= messages_->seq(); k++) {
    const LineLog::Line* l = messages_->get(k);
    if (l) put("t=%10.3f  %s\r\n", (double)l->t / 1000.0, l->text);
  }
  r.status = 200;
  r.content_type = "text/plain; charset=utf-8";
  r.filename = "bitacora_hart.txt";
  r.data = buf_;
  r.len = n;
}

// ------------------------------------------------------------ ajustes (S4)
void Api::settings_obj_(JsonOut& j) {
  const Settings& s = app_.settings();
  j.key("tx_amp").integer(s.tx_amp)
      .key("dac_centro").integer(s.dac_center)
      .key("cd_on").integer(s.cd_on)
      .key("cd_off").integer(s.cd_off)
      .key("maestro").str(s.primary ? "primario" : "secundario")
      .key("wifi_ssid").str(s.wifi_ssid)
      .key("wifi_clave_de_fabrica").boolean(s.default_pass())   // la clave NUNCA sale de la placa
      .key("aplicado").boolean(app_.settings_applied());
  j.key("mvpp").begin_obj()
      .key("tx_250_ohm").num(s.tx_amp * SET_TX_MVPP_PER_COUNT, 0)
      .key("cd_on").num(ModemTools::counts_to_mvpp(s.cd_on), 0)
      .key("cd_off").num(ModemTools::counts_to_mvpp(s.cd_off), 0)
      .end_obj();
  j.key("rangos").begin_obj()
      .key("tx_amp").begin_arr().integer(SET_TX_AMP_MIN).integer(SET_TX_AMP_MAX).end_arr()
      .key("dac_centro").begin_arr().integer(SET_DAC_CENTER_MIN).integer(SET_DAC_CENTER_MAX).end_arr()
      .key("cd_on").begin_arr().integer(SET_CD_ON_MIN).integer(SET_CD_ON_MAX).end_arr()
      .key("cd_off").begin_arr().integer(SET_CD_OFF_MIN).integer(SET_CD_ON_MAX - SET_CD_GAP).end_arr()
      .key("cd_separacion").integer(SET_CD_GAP)
      .key("wifi_clave").begin_arr().integer(SET_PASS_MIN).integer(SET_PASS_MAX).end_arr()
      .end_obj();
  j.key("fabrica").begin_obj()
      .key("tx_amp").integer(HART_DAC_AMPLITUDE).key("dac_centro").integer(HART_DAC_CENTER)
      .key("cd_on").integer(HART_CD_ON_COUNTS).key("cd_off").integer(HART_CD_OFF_COUNTS)
      .key("maestro").str(HART_PRIMARY_MASTER ? "primario" : "secundario").key("wifi_ssid").str(WIFI_AP_SSID)
      .end_obj();
}

void Api::settings_post_(const HttpRequest& q, HttpResponse& r) {
  Settings s = app_.settings();
  char val[96], why[200];
  int found = 0;
  for (int i = 0; i < N_SETTING_KEYS; i++) {
    const char* k = SETTING_KEYS[i];
    char quoted[24];
    snprintf(quoted, sizeof quoted, "\"%s\"", k);
    if (!q.body || !strstr(q.body, quoted)) continue;
    if (!body_get_text(q.body, k, val, sizeof val)) { error_(r, 400, "valor invalido para %s", k); return; }
    if (!settings_set(s, k, val, why, sizeof why)) { error_(r, 400, "%s", why); return; }
    found++;
  }
  if (!found) {
    error_(r, 400, "no hay ajustes en el cuerpo (tx_amp, dac_centro, cd_on, cd_off, maestro, wifi_ssid, wifi_clave)");
    return;
  }
  bool saved = false;
  if (!app_.update_settings(s, saved, why, sizeof why)) { error_(r, 400, "%s", why); return; }
  JsonOut j(buf_, cap_);
  j.begin_obj().key("guardado").boolean(saved).key("cambiados").integer(found);
  settings_obj_(j);
  j.end_obj();
  finish_json_(j, r);
}

// --------------------------------------------------------- calibración (S4)
void Api::cal_obj_(JsonOut& j) {
  App::CalView v = app_.cal_view();
  const hart::MeasCal& k = app_.meas().cal();
  bool active = v.kind != App::CalKind::NO_CAL;
  j.key("activa").boolean(active);
  j.key("tipo");
  if (active) j.str(v.kind == App::CalKind::CURRENT ? "ma" : "v"); else j.null();
  j.key("paso");
  if (!active) j.null();
  else j.str(v.step == App::CalStep::CAPTURE_1 ? "midiendo_1" : v.step == App::CalStep::WAIT_USER ? "esperando" : "midiendo_2");
  j.key("ref1");
  if (active) j.num(v.ref1, 3); else j.null();
  j.key("ref2");
  if (active) j.num(v.ref2, 3); else j.null();
  j.key("crudo1");
  if (active && v.step != App::CalStep::CAPTURE_1) j.num(v.raw1, 4); else j.null();
  j.key("lecturas").integer(v.n).key("de").integer(v.need);
  j.key("actual").begin_obj()
      .key("ma_ganancia").num(k.ma_gain, 5).key("ma_offset").num(k.ma_offset, 4)
      .key("v_ganancia").num(k.v_gain, 5).key("v_offset").num(k.v_offset, 3)
      .key("de_fabrica").boolean(k.ma_gain == 1.0f && k.ma_offset == 0.0f && k.v_gain == 1.0f && k.v_offset == 0.0f)
      .end_obj();
  j.key("mensaje").begin_obj().key("seq").integer((long)app_.cal_message_seq()).key("texto").str(app_.cal_message()).end_obj();
  // lo que mide la placa ahora, sin calibrar y calibrado (para comparar con el patrón)
  hart::LoopMeasurement m;
  bool ok = app_.meas().get(m);
  j.key("medicion").begin_obj().key("ok").boolean(ok);
  if (ok) {
    j.key("ma").num(m.loop_ma, 4).key("ma_crudo").num(app_.meas().raw_ma(), 4)
        .key("v").num(m.terminal_v, 3).key("v_crudo").num(app_.meas().raw_v(), 3);
  }
  j.end_obj();
}

void Api::cal_post_(const HttpRequest& q, HttpResponse& r) {
  char acc[16] = "", why[220];
  if (!body_get_text(q.body, "accion", acc, sizeof acc)) {
    error_(r, 400, "falta \"accion\": iniciar | siguiente | cancelar | borrar");
    return;
  }
  int status = 200;
  if (strcmp(acc, "iniciar") == 0) {
    char tipo[4] = "";
    float r1 = 0, r2 = 0;
    if (!body_get_text(q.body, "tipo", tipo, sizeof tipo) || (strcmp(tipo, "ma") != 0 && strcmp(tipo, "v") != 0)) {
      error_(r, 400, "\"tipo\" debe ser \"ma\" o \"v\"");
      return;
    }
    if (!body_get_float(q.body, "ref1", r1) || !body_get_float(q.body, "ref2", r2)) {
      error_(r, 400, "faltan \"ref1\" y \"ref2\": las lecturas del patron en los 2 puntos");
      return;
    }
    if (!app_.cal_begin(strcmp(tipo, "ma") == 0, r1, r2, why, sizeof why)) { error_(r, 409, "%s", why); return; }
    status = 202;
  } else if (strcmp(acc, "siguiente") == 0) {
    if (!app_.cal_next(why, sizeof why)) { error_(r, 409, "%s", why); return; }
    status = 202;
  } else if (strcmp(acc, "cancelar") == 0) {
    if (!app_.cal_cancel()) { error_(r, 409, "no hay calibracion en curso"); return; }
  } else if (strcmp(acc, "borrar") == 0) {
    if (!app_.cal_factory()) { error_(r, 500, "calibracion de fabrica aplicada, pero no se pudo guardar"); return; }
  } else {
    error_(r, 400, "accion desconocida '%s': iniciar | siguiente | cancelar | borrar", acc);
    return;
  }
  JsonOut j(buf_, cap_);
  j.begin_obj();
  cal_obj_(j);
  j.end_obj();
  finish_json_(j, r, status);
}

// -------------------------------------------------------------- nivel (S4)
void Api::level_obj_(JsonOut& j) {
  ModemTools* m = app_.modem();
  j.key("midiendo").boolean(m && m->level_running());
  j.key("resultado");
  if (!m || !m->last_level().valid) {
    j.null();
  } else {
    const ModemTools::LevelResult& v = m->last_level();
    j.begin_obj()
        .key("seq").integer((long)v.seq).key("t").integer((long)v.t).key("ms").integer((long)v.ms)
        .key("portadora_pct").integer(v.carrier_pct);
    j.key("pico_mvpp");
    if (v.has_peak) j.num(ModemTools::counts_to_mvpp(v.peak_counts), 0); else j.null();
    j.key("pico_cuentas");
    if (v.has_peak) j.num(v.peak_counts, 0); else j.null();
    j.key("piso_mvpp");
    if (v.has_floor) j.num(ModemTools::counts_to_mvpp(v.floor_counts), 0); else j.null();
    j.key("piso_cuentas");
    if (v.has_floor) j.num(v.floor_counts, 0); else j.null();
    j.key("cd_on_mvpp").num(ModemTools::counts_to_mvpp(v.cd_on), 0)
        .key("cd_off_mvpp").num(ModemTools::counts_to_mvpp(v.cd_off), 0)
        .end_obj();
  }
}

void Api::level_post_(const HttpRequest& q, HttpResponse& r) {
  ModemTools* m = app_.modem();
  if (!m) { error_(r, 409, "esta placa no tiene las pruebas del modem conectadas"); return; }
  uint32_t s = 2;
  if (q.body && strstr(q.body, "\"s\"") && !body_get_uint(q.body, "s", 10, s)) { error_(r, 400, "\"s\" va de 1 a 10 segundos"); return; }
  if (s < 1) s = 1;
  if (m->level_running()) { error_(r, 409, "ya se esta midiendo el nivel"); return; }
  if (!m->start_level(s * 1000u)) { error_(r, 409, "hay una prueba del modem en curso (autoprueba)"); return; }
  JsonOut j(buf_, cap_);
  j.begin_obj().key("ok").boolean(true).key("ms").integer((long)(s * 1000u)).end_obj();
  finish_json_(j, r, 202);
}

// ----------------------------------------------------------- escritura (S5)
static const char* guard_code(hart::GuardResult g) {
  switch (g) {
    case hart::GuardResult::OK: return "OK";
    case hart::GuardResult::NOT_A_WRITE: return "NOT_A_WRITE";
    case hart::GuardResult::DISABLED_AT_BUILD: return "DISABLED_AT_BUILD";
    case hart::GuardResult::SWITCH_OFF: return "SWITCH_OFF";
    case hart::GuardResult::NOT_IDENTIFIED: return "NOT_IDENTIFIED";
    case hart::GuardResult::WRITE_PROTECTED: return "WRITE_PROTECTED";
    case hart::GuardResult::NEEDS_LOOP_ACK: return "NEEDS_LOOP_ACK";
    case hart::GuardResult::NEEDS_EXPERT: return "NEEDS_EXPERT";
    case hart::GuardResult::SECONDARY_NO_CMD38: return "SECONDARY_NO_CMD38";
    case hart::GuardResult::BAD_ARGUMENT: return "BAD_ARGUMENT";
    case hart::GuardResult::NO_PENDING: return "NO_PENDING";
    case hart::GuardResult::TOKEN_MISMATCH: return "TOKEN_MISMATCH";
    case hart::GuardResult::EXPIRED: return "EXPIRED";
    case hart::GuardResult::DEVICE_CHANGED: return "DEVICE_CHANGED";
  }
  return "?";
}

static const char* rc_class_text(hart::RcClass c) {
  switch (c) {
    case hart::RcClass::OK: return "ok";
    case hart::RcClass::WARNING: return "aviso";
    case hart::RcClass::ERROR: return "error";
    case hart::RcClass::COMM_ERROR: return "error_com";
    case hart::RcClass::BUSY: return "ocupado";
  }
  return "?";
}

static const char* risk_code(hart::WriteRisk r) {
  switch (r) {
    case hart::WriteRisk::INFO: return "informativo";
    case hart::WriteRisk::CONFIG: return "configuracion";
    case hart::WriteRisk::FORCES_OUTPUT: return "fuerza_salida";
  }
  return "?";
}

void Api::write_obj_(JsonOut& j) {
  WriteService* w = app_.writer();
  j.key("disponible").boolean(w != nullptr && HART_ALLOW_WRITES != 0);
  j.key("dip").boolean(app_.write_switch_on());
  j.key("modo").str(app_.loop().powered() ? "ALIMENTAR" : "LAZO");
  if (!w) { j.key("estado").null().key("pendiente").null().key("resultado").null(); return; }
  j.key("estado").str(write_state_name(w->state()));
  j.key("pendiente");
  if (w->state() == WriteService::State::PENDING) {
    const WriteService::Pending& p = w->pending();
    j.begin_obj()
        .key("dir").integer(p.poll).key("tag").str(p.tag).key("campo").str(write_field_name(p.field))
        .key("cmd").integer(p.req.cmd).key("comando").str(text_or(hart::write_command_name(p.req.cmd), "?"))
        .key("riesgo").str(risk_code(hart::write_risk(p.req.cmd)))
        .key("antes").str(p.before).key("despues").str(p.after)
        .key("bypass").boolean(p.opt.bypass).key("experto").boolean(p.opt.expert)
        .key("token").integer(p.token)
        .key("vence_ms").integer((long)w->pending_left_ms());
    if (p.field == WriteField::LOOP_TEST || p.field == WriteField::CURRENT_TRIM)
      j.key("medicion").str(meas_source_name(p.opt.meas));
    if (p.field == WriteField::LOOP_TEST) {
      j.key("puntos").begin_arr();
      for (uint8_t i = 0; i < p.npoints; i++) j.num(p.points[i], 3);
      j.end_arr().key("espera_s").integer((long)(p.hold_ms / 1000u));
    }
    j.end_obj();
  } else {
    j.null();
  }
  // S5b: corriente fija vigente y operación en curso
  j.key("fija");
  const WriteService::Fixed& fx = w->fixed();
  if (fx.active) {
    j.begin_obj().key("dir").integer(fx.poll).key("tag").str(fx.tag).key("ma").num(fx.ma, 3)
        .key("desde_s").integer((long)((app_.now_ms() - fx.t0) / 1000u))
        .key("sale_en_s").integer((long)((w->fixed_idle_left_ms() + 999u) / 1000u))
        .key("origen").str(fx.web ? "pagina" : "cli").key("saliendo").boolean(w->exiting())
        .end_obj();
  } else {
    j.null();
  }
  j.key("operacion");
  WriteService::OpStatus op = w->op_status();
  if (op.running) {
    const WriteService::Result& rs = w->last();
    j.begin_obj().key("tipo").str(write_field_name(rs.field)).key("dir").integer(rs.poll).key("tag").str(rs.tag)
        .key("medicion").str(meas_source_name(rs.meas)).key("espera_lectura").boolean(op.waiting_reading)
        .key("punto_ma").num(op.level_ma, 3).key("aviso").str(op.note).end_obj();
  } else {
    j.null();
  }
  j.key("resultado");
  const WriteService::Result& s = w->last();
  if (!s.valid) { j.null(); return; }
  j.begin_obj()
      .key("seq").integer((long)s.seq).key("dir").integer(s.poll).key("tag").str(s.tag)
      .key("campo").str(write_field_name(s.field)).key("cmd").integer(s.cmd)
      .key("terminada").boolean(w->state() == WriteService::State::DONE)
      .key("enviada").boolean(s.sent).key("respondio").boolean(s.answered)
      .key("ok").boolean(s.ok);
  j.key("rc");
  if (s.answered) j.integer(s.rc); else j.null();
  j.key("clase").str(s.answered ? rc_class_text(s.cls) : "sin_respuesta")
      .key("rc_texto").str(s.answered ? hart::write_rc_text(s.cmd, s.rc) : "")
      .key("eco_ok").boolean(s.echo_ok).key("verificado").boolean(s.verified)
      .key("antes").str(s.before).key("despues").str(s.after).key("releido").str(s.reread)
      .key("texto").str(s.text);
  if (s.field == WriteField::RAW) j.key("respuesta_hex").str(s.resp_hex);
  if (s.field == WriteField::LOOP_TEST) {
    j.key("puntos").begin_arr();
    for (uint8_t i = 0; i < s.npoints; i++) {
      const hart::LoopCheckPoint& pt = s.points[i];
      bool tried = pt.set_ma >= 0.0f;
      j.begin_obj().key("fijado").num(tried ? pt.set_ma : w->pending().points[i], 3).key("probado").boolean(tried)
          .key("ok").boolean(pt.ok);
      j.key("medido");
      if (pt.ok) j.num(pt.measured_ma, 4); else j.null();
      j.key("error_ma");
      if (pt.ok) j.num(pt.measured_ma - pt.set_ma, 4); else j.null();
      j.end_obj();
    }
    j.end_arr();
  }
  if (s.field == WriteField::CURRENT_TRIM) {
    const hart::TrimResult& t = s.trim;
    j.key("ajuste").begin_obj().key("ok").boolean(t.ok)
        .key("cero_antes").num(t.zero_before, 4).key("cero_despues").num(t.zero_after, 4)
        .key("ganancia_antes").num(t.gain_before, 4).key("ganancia_despues").num(t.gain_after, 4)
        .key("error").str(t.error ? t.error : "").end_obj();
  }
  if (s.field == WriteField::LOOP_TEST || s.field == WriteField::CURRENT_TRIM)
    j.key("medicion").str(meas_source_name(s.meas)).key("salio_de_corriente_fija").boolean(s.fixed_exit_ok);
  j.end_obj();
}

void Api::write_prepare_(const HttpRequest& q, HttpResponse& r) {
  WriteService* w = app_.writer();
  if (!w) { error_(r, 409, "esta placa no tiene la escritura conectada"); return; }
  uint32_t poll = 0;
  char campo[20] = "", valor[96] = "", med[16] = "";
  WriteOptions opt;
  opt.web = true;
  WriteField f = WriteField::TAG;
  if (!body_get_uint(q.body, "dir", 63, poll)) { error_(r, 400, "falta \"dir\" (direccion de sondeo 0..63)"); return; }
  if (!body_get_text(q.body, "campo", campo, sizeof campo) || !write_field_parse(campo, f)) {
    error_(r, 400, "\"campo\" debe ser: tag, descriptor, fecha, mensaje, tag_largo, ensamble, rango, urv_actual, "
           "lrv_actual, unidades, amortiguamiento, funcion, cero, corriente, prueba_lazo, ajuste_ma, direccion, "
           "reset o crudo");
    return;
  }
  if (q.body && strstr(q.body, "\"valor\"") && !body_get_text(q.body, "valor", valor, sizeof valor)) {
    error_(r, 400, "\"valor\" invalido (texto de hasta 95 caracteres)");
    return;
  }
  body_get_bool(q.body, "bypass", opt.bypass);
  body_get_bool(q.body, "experto", opt.expert);
  if (body_get_text(q.body, "medicion", med, sizeof med)) {
    if (str_eq(med, "placa")) opt.meas = MeasSource::BOARD;
    else if (str_eq(med, "multimetro")) opt.meas = MeasSource::METER;
    else if (!str_eq(med, "auto")) { error_(r, 400, "\"medicion\" debe ser auto, placa o multimetro"); return; }
  }
  hart::GuardResult g;
  char why[240];
  if (!w->prepare((uint8_t)poll, f, valor, opt, g, why, sizeof why)) {
    JsonOut j(buf_, cap_);
    j.begin_obj().key("error").str(why).key("codigo").str(guard_code(g)).end_obj();
    finish_json_(j, r, g == hart::GuardResult::BAD_ARGUMENT ? 400 : 409);
    return;
  }
  JsonOut j(buf_, cap_);
  j.begin_obj();
  write_obj_(j);
  j.end_obj();
  finish_json_(j, r);
}

void Api::write_commit_(const HttpRequest& q, HttpResponse& r) {
  WriteService* w = app_.writer();
  if (!w) { error_(r, 409, "esta placa no tiene la escritura conectada"); return; }
  uint32_t token = 0;
  if (!body_get_uint(q.body, "token", 65535, token)) { error_(r, 400, "falta \"token\" (el que dio /api/write/prepare)"); return; }
  hart::GuardResult g;
  char why[240];
  if (!w->commit((uint16_t)token, g, why, sizeof why)) {
    JsonOut j(buf_, cap_);
    j.begin_obj().key("error").str(why).key("codigo").str(guard_code(g)).end_obj();
    finish_json_(j, r, 409);
    return;
  }
  JsonOut j(buf_, cap_);
  j.begin_obj();
  write_obj_(j);
  j.end_obj();
  finish_json_(j, r, 202);
}

// ------------------------------------------------------------ inventario
namespace {
// CSV para Excel: UTF-8 con BOM, coma como separador, punto decimal, textos entre comillas
struct Csv {
  char* out;
  size_t cap, n = 0;
  bool overflow = false, first = true;
  Csv(char* o, size_t c) : out(o), cap(c) { if (cap) out[0] = '\0'; }
  void put(char c) {
    if (overflow || n + 1 >= cap) { overflow = true; return; }
    out[n++] = c;
    out[n] = '\0';
  }
  void puts(const char* s) { while (*s) put(*s++); }
  void sep() { if (!first) put(','); first = false; }
  void text(const char* s) {
    sep();
    put('"');
    for (; *s; s++) { if (*s == '"') put('"'); put(*s); }
    put('"');
  }
  void latin1(const char* s) {        // ISO Latin-1 -> UTF-8
    sep();
    put('"');
    for (const unsigned char* p = (const unsigned char*)s; *p; p++) {
      if (*p == '"') put('"');
      if (*p < 0x80) put((char)*p);
      else { put((char)(0xC0 | (*p >> 6))); put((char)(0x80 | (*p & 0x3F))); }
    }
    put('"');
  }
  void num(double v, const char* fmt = "%.7g") {
    sep();
    if (isnan(v) || isinf(v)) return;
    char t[32];
    snprintf(t, sizeof t, fmt, v);
    puts(t);
  }
  void integer(long v) { char t[24]; snprintf(t, sizeof t, "%ld", v); sep(); puts(t); }
  void empty() { sep(); }
  void row_end() { puts("\r\n"); first = true; }
};
}  // namespace

static const char* const INVENTORY_FIELDS[] = {
    "direccion", "tag", "long_tag", "descriptor", "message", "fecha", "fabricante_id", "fabricante",
    "tipo_equipo", "id_equipo", "hart_rev", "rev_equipo", "rev_sw", "rev_hw", "lrv", "urv", "unidades",
    "amortiguamiento_s", "funcion_transferencia", "alarma", "proteccion_escritura", "numero_serie_sensor",
    "limites_sensor", "ma_medido", "v_bornes", "info_completa"};
static const int N_INVENTORY_FIELDS = (int)(sizeof INVENTORY_FIELDS / sizeof INVENTORY_FIELDS[0]);

// mA medidos por la placa: solo con un equipo en la dirección 0 y corriente por el shunt
static bool measured_for(const App& a, const DeviceCache& c, uint8_t poll, float& ma, float& v, bool& vok) {
  hart::LoopMeasurement m;
  vok = a.meas().get(m);
  v = m.terminal_v;
  ma = m.loop_ma;
  return vok && poll == 0 && c.count() == 1 && fabsf(m.loop_ma) >= 0.5f;
}

void Api::inventory_obj_(JsonOut& j, const DeviceInfo& d) {
  const hart::Cmd0& c = d.c0;
  char id[16], ty[12], f[16], lim[64];
  id_text(id, sizeof id, c.device_id);
  type_text(ty, sizeof ty, c);
  j.begin_obj();
  j.key("direccion").integer(d.poll);
  j.key("tag").str(d.has13 ? d.c13.tag : "");
  j.key("long_tag").str_latin1(d.has20 ? d.c20.long_tag : "");
  j.key("descriptor").str(d.has13 ? d.c13.descriptor : "");
  j.key("message").str(d.has12 ? d.c12.message : "");
  j.key("fecha");
  if (d.has13) { snprintf(f, sizeof f, "%02u/%02u/%u", d.c13.day, d.c13.month, d.c13.year); j.str(f); }
  else j.null();
  j.key("fabricante_id").integer(c.manufacturer());
  j.key("fabricante").str(text_or(hart::manufacturer_text(c.manufacturer()), "?"));
  j.key("tipo_equipo").str(ty);
  j.key("id_equipo").str(id);
  j.key("hart_rev").integer(c.hart_revision);
  j.key("rev_equipo").integer(c.device_revision);
  j.key("rev_sw").integer(c.software_revision);
  j.key("rev_hw").integer(c.hardware_revision);
  if (d.has15) {
    j.key("lrv").num(d.c15.lrv).key("urv").num(d.c15.urv);
    j.key("unidades").str(text_or(hart::unit_text(d.c15.range_units), "?"));
    j.key("amortiguamiento_s").num(d.c15.damping_s);
    j.key("funcion_transferencia").str(text_or(hart::transfer_function_text(d.c15.transfer_fn), "?"));
    j.key("alarma").str(text_or(hart::alarm_selection_text(d.c15.alarm_code), "?"));
    j.key("proteccion_escritura").str(text_or(hart::write_protect_text(d.c15.write_protect), "?"));
  } else {
    j.key("lrv").null().key("urv").null().key("unidades").null().key("amortiguamiento_s").null();
    j.key("funcion_transferencia").null().key("alarma").null().key("proteccion_escritura").null();
  }
  if (d.has14) {
    snprintf(lim, sizeof lim, "%.7g .. %.7g %s", d.c14.lower_limit, d.c14.upper_limit,
             text_or(hart::unit_text(d.c14.units), "?"));
    j.key("numero_serie_sensor").integer((long)d.c14.sensor_serial).key("limites_sensor").str(lim);
  } else {
    j.key("numero_serie_sensor").null().key("limites_sensor").null();
  }
  float ma = 0, v = 0;
  bool vok = false;
  bool cmp = measured_for(app_, app_.hart()->cache(), d.poll, ma, v, vok);
  j.key("ma_medido");
  if (cmp) j.num(ma, 3); else j.null();
  j.key("v_bornes");
  if (vok) j.num(v, 2); else j.null();
  j.key("info_completa").boolean(d.info_done);
  j.end_obj();
}

size_t Api::inventory_csv_(char* out, size_t cap, const DeviceCache& cache, int only_poll) {
  Csv c(out, cap);
  c.puts("\xEF\xBB\xBF");   // BOM: Excel lee los acentos del TAG largo
  for (int i = 0; i < N_INVENTORY_FIELDS; i++) c.text(INVENTORY_FIELDS[i]);
  c.row_end();
  char id[16], ty[12], f[16], lim[64];
  for (int poll = 0; poll < 64; poll++) {
    if (only_poll >= 0 && poll != only_poll) continue;
    const DeviceInfo* dp = cache.get((uint8_t)poll);
    if (!dp) continue;
    const DeviceInfo& d = *dp;
    const hart::Cmd0& k = d.c0;
    id_text(id, sizeof id, k.device_id);
    type_text(ty, sizeof ty, k);
    c.integer(d.poll);
    c.text(d.has13 ? d.c13.tag : "");
    c.latin1(d.has20 ? d.c20.long_tag : "");
    c.text(d.has13 ? d.c13.descriptor : "");
    c.text(d.has12 ? d.c12.message : "");
    if (d.has13) { snprintf(f, sizeof f, "%02u/%02u/%u", d.c13.day, d.c13.month, d.c13.year); c.text(f); }
    else c.empty();
    c.integer(k.manufacturer());
    c.text(text_or(hart::manufacturer_text(k.manufacturer()), "?"));
    c.text(ty);
    c.text(id);
    c.integer(k.hart_revision);
    c.integer(k.device_revision);
    c.integer(k.software_revision);
    c.integer(k.hardware_revision);
    if (d.has15) {
      c.num(d.c15.lrv);
      c.num(d.c15.urv);
      c.text(text_or(hart::unit_text(d.c15.range_units), "?"));
      c.num(d.c15.damping_s);
      c.text(text_or(hart::transfer_function_text(d.c15.transfer_fn), "?"));
      c.text(text_or(hart::alarm_selection_text(d.c15.alarm_code), "?"));
      c.text(text_or(hart::write_protect_text(d.c15.write_protect), "?"));
    } else {
      for (int e = 0; e < 7; e++) c.empty();
    }
    if (d.has14) {
      c.integer((long)d.c14.sensor_serial);
      snprintf(lim, sizeof lim, "%.7g .. %.7g %s", d.c14.lower_limit, d.c14.upper_limit,
               text_or(hart::unit_text(d.c14.units), "?"));
      c.text(lim);
    } else {
      c.empty();
      c.empty();
    }
    float ma = 0, v = 0;
    bool vok = false;
    if (measured_for(app_, cache, d.poll, ma, v, vok)) c.num(ma, "%.3f"); else c.empty();
    if (vok) c.num(v, "%.2f"); else c.empty();
    c.text(d.info_done ? "si" : "no");
    c.row_end();
  }
  return c.overflow ? 0 : c.n;
}

void Api::export_(const HttpRequest& q, HttpResponse& r) {
  char fmt[8] = "json";
  if (q.query && strstr(q.query, "fmt=") && !query_get(q.query, "fmt", fmt, sizeof fmt)) fmt[0] = '\0';
  bool csv = strcmp(fmt, "csv") == 0;
  if (!csv && strcmp(fmt, "json") != 0) { error_(r, 400, "?fmt= debe ser json o csv"); return; }
  int only = -1;
  if (q.query && strstr(q.query, "addr=")) {
    uint8_t p = 0;
    if (!addr_arg_(q, r, p)) return;
    if (!device_or_404_(p, r)) return;
    only = p;
  }
  HartService* s = app_.hart();
  if (!s || s->cache().count() == 0) { error_(r, 404, "no hay equipos que exportar: escanea primero"); return; }
  if (csv) {
    size_t n = inventory_csv_(buf_, cap_, s->cache(), only);
    if (!n) { error_(r, 500, "el inventario no cabe en el bufer de la API (%u bytes)", (unsigned)cap_); return; }
    r.status = 200;
    r.content_type = "text/csv; charset=utf-8";
    r.filename = "inventario_hart.csv";
    r.data = buf_;
    r.len = n;
    return;
  }
  JsonOut j(buf_, cap_);
  j.begin_obj()
      .key("formato").str("inventario HART DIY")
      .key("version").str(HART_DIY_APP_VERSION)
      .key("t_ms").integer((long)app_.now_ms());
  j.key("equipos").begin_arr();
  for (int poll = 0; poll < 64; poll++) {
    if (only >= 0 && poll != only) continue;
    const DeviceInfo* d = s->cache().get((uint8_t)poll);
    if (d) inventory_obj_(j, *d);
  }
  j.end_arr().end_obj();
  finish_json_(j, r);
  if (r.status == 200) r.filename = "inventario_hart.json";
}

}  // namespace app

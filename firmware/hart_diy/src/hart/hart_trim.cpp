// hart_trim.cpp — ver hart_trim.h
#include "hart_trim.h"
#include <math.h>

namespace hart {

static bool send_ok(TrimIO& io, const WriteRequest& q, Frame& r, TrimResult& res) {
  res.last_cmd = q.cmd;
  for (int attempt = 0; attempt < 3; attempt++) {
    if (!io.transact(q, r)) { res.error = "el equipo no respondio"; io.wait_ms(300); continue; }
    res.last_rc = r.response_code();
    RcClass k = classify_rc(q.cmd, r.response_code());
    if (k == RcClass::BUSY) { io.wait_ms(500); continue; }
    if (k == RcClass::OK || k == RcClass::WARNING) { res.error = nullptr; return true; }
    res.error = write_rc_text(q.cmd, r.response_code());
    return false;
  }
  if (!res.error) res.error = "el equipo sigue ocupado";
  return false;
}

static bool measure_avg(TrimIO& io, float& out) {
  float s = 0; int n = 0;
  for (int i = 0; i < 4; i++) {
    float v;
    if (io.measure_ma(v)) { s += v; n++; }
    io.wait_ms(100);
  }
  if (!n) return false;
  out = s / n;
  return true;
}

static void exit_fixed(TrimIO& io) {
  WriteRequest e; Frame r;
  req_fixed_current(0.0f, e);
  for (int i = 0; i < 3; i++) {             // insistir: dejar el lazo en corriente fija es grave
    if (io.transact(e, r) && classify_rc(e.cmd, r.response_code()) == RcClass::OK) return;
    io.wait_ms(300);
  }
  io.report("ATENCION: no se pudo confirmar la salida de corriente fija; reintenta o apaga el equipo");
}

// Fija 'level', mide, y ajusta con 'trim_cmd_gain' hasta la tolerancia.
static bool trim_point(TrimIO& io, const TrimOptions& o, float level, bool gain,
                       float& before, float& after, TrimResult& res) {
  WriteRequest q; Frame r;
  req_fixed_current(level, q);
  if (!send_ok(io, q, r, res)) return false;
  io.wait_ms(o.settle_ms);
  float m;
  if (!measure_avg(io, m)) { res.error = "no se pudo medir la corriente del lazo"; return false; }
  before = m;
  if (fabsf(m - level) > (gain ? 1.0f : 0.5f)) {
    res.error = "la corriente medida no corresponde al punto fijado: revisa que el lazo pase "
                "por el shunt de la placa o por tu multimetro";
    return false;
  }
  for (uint8_t it = 0; it < o.max_iter && fabsf(m - level) > o.tol_ma; it++) {
    if (!req_trim_current(gain, m, q)) { res.error = "medicion fuera de rango para el ajuste"; return false; }
    if (!send_ok(io, q, r, res)) return false;
    io.wait_ms(o.settle_ms);
    if (!measure_avg(io, m)) { res.error = "no se pudo medir la corriente del lazo"; return false; }
  }
  after = m;
  return true;
}

TrimResult run_current_trim(TrimIO& io, const TrimOptions& o) {
  TrimResult res;
  io.report("Ajuste 4-20 mA: fijando 4 mA");
  float dummy;
  bool ok = trim_point(io, o, 4.0f, false, res.zero_before, res.zero_after, res);
  if (ok) { io.report("Ajuste 4-20 mA: fijando 20 mA"); ok = trim_point(io, o, 20.0f, true, res.gain_before, res.gain_after, res); }
  if (ok) {   // el ajuste de ganancia puede mover el cero en algunos equipos: verificar
    io.report("Ajuste 4-20 mA: verificando 4 mA");
    ok = trim_point(io, o, 4.0f, false, dummy, res.zero_after, res);
  }
  exit_fixed(io);
  if (ok) {
    res.ok = fabsf(res.zero_after - 4.0f) <= o.tol_ma && fabsf(res.gain_after - 20.0f) <= o.tol_ma;
    if (!res.ok) res.error = "no se alcanzo la tolerancia: revisa la medicion de referencia";
  }
  return res;
}

bool run_loop_check(TrimIO& io, const float* pts, uint8_t n, LoopCheckPoint* out, uint32_t settle_ms) {
  TrimResult tmp; WriteRequest q; Frame r;
  bool all = true;
  for (uint8_t i = 0; i < n; i++) {
    out[i].set_ma = pts[i]; out[i].ok = false;
    if (!req_fixed_current(pts[i], q) || !send_ok(io, q, r, tmp)) { all = false; break; }
    io.wait_ms(settle_ms);
    out[i].ok = measure_avg(io, out[i].measured_ma);
    all = all && out[i].ok;
  }
  exit_fixed(io);
  return all;
}

}  // namespace hart

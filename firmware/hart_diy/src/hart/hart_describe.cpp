// hart_describe.cpp — ver hart_describe.h
#include "hart_describe.h"
#include "hart_app.h"
#include <stdio.h>
#include <string.h>
#include <stdarg.h>

namespace hart {

namespace {
struct Out {
  char* p; size_t max, n;
  void f(const char* fmt, ...) {
    if (n + 1 >= max) return;
    va_list ap; va_start(ap, fmt);
    int k = vsnprintf(p + n, max - n, fmt, ap);
    va_end(ap);
    if (k > 0) n += ((size_t)k < max - n) ? (size_t)k : (max - n - 1);
  }
};
const char* u(uint8_t c) { const char* t = unit_text(c); return t ? t : "?"; }
}

size_t describe_frame(const Frame& fr, char* out, size_t max) {
  if (!max) return 0;
  out[0] = 0;
  Out o{out, max, 0};
  const char* ty = fr.type() == FrameType::STX ? "STX(maestro->equipo)" :
                   fr.type() == FrameType::ACK ? "ACK(equipo->maestro)" :
                   fr.type() == FrameType::BACK ? "BACK(burst)" : "??";
  o.f("%s %s ", fr.ok() ? "OK " : "ERR", ty);
  if (fr.addr.is_long)
    o.f("dir=%02X%02X%02X%02X%02X ", fr.addr.b[0], fr.addr.b[1], fr.addr.b[2], fr.addr.b[3], fr.addr.b[4]);
  else
    o.f("dir=%u ", fr.addr.poll());
  o.f("%s cmd=%u bc=%u pre=%u", fr.from_primary_master() ? "M1" : "M2", fr.command, fr.byte_count, fr.preambles);
  if (!fr.checksum_ok) o.f(" [checksum MAL]");
  if (fr.char_errors) o.f(" [paridad/framing]");
  if (fr.is_response() && fr.byte_count >= 2) {
    uint8_t rc = fr.response_code();
    if (rc & 0x80) { char t[96]; comm_error_text(rc, t, sizeof t); o.f("\n  ERROR COMUNICACION: %s", t); }
    else o.f("\n  respuesta=%u (%s)", rc, response_code_text(rc));
    char st[200]; device_status_text(fr.device_status(), st, sizeof st);
    o.f("  estado=0x%02X (%s)", fr.device_status(), st);
  }
  const uint8_t* p = fr.is_response() ? fr.payload() : fr.data;
  uint8_t n = fr.is_response() ? fr.payload_len() : fr.byte_count;
  if (n) {
    o.f("\n  datos:");
    for (uint8_t i = 0; i < n; i++) o.f(" %02X", p[i]);
  }
  if (!fr.is_response() || !fr.ok() || (fr.response_code() & 0x80)) return o.n;
  switch (fr.command) {
    case 0: {
      Cmd0 c; if (!decode_cmd0(p, n, c)) break;
      const char* mf = manufacturer_text(c.manufacturer());
      o.f("\n  cmd0: fabricante=0x%02X(%s) tipo=0x%04X HART=%u rev.equipo=%u sw=%u hw=%u ID=%06lX preamb.req=%u",
          c.manufacturer(), mf ? mf : "?", c.expanded_device_type, c.hart_revision, c.device_revision,
          c.software_revision, c.hardware_revision, (unsigned long)c.device_id, c.min_preambles_m2s);
      if (c.has_h6) o.f(" contador.config=%u vars=%u", c.config_change_counter, c.max_device_vars);
      break;
    }
    case 1: { Cmd1 c; if (decode_cmd1(p, n, c)) o.f("\n  PV = %.4g %s (u=%u)", c.pv, u(c.units), c.units); break; }
    case 2: { Cmd2 c; if (decode_cmd2(p, n, c)) o.f("\n  lazo = %.3f mA, %.2f %% del rango", c.current_ma, c.percent); break; }
    case 3: {
      Cmd3 c; if (!decode_cmd3(p, n, c)) break;
      o.f("\n  lazo = %.3f mA", c.current_ma);
      const char* nm[4] = {"PV", "SV", "TV", "QV"};
      for (int i = 0; i < c.n_vars; i++) o.f(" | %s = %.4g %s", nm[i], c.value[i], u(c.units[i]));
      break;
    }
    case 12: { Cmd12 c; if (decode_cmd12(p, n, c)) o.f("\n  mensaje = '%s'", c.message); break; }
    case 13: { Cmd13 c; if (decode_cmd13(p, n, c)) o.f("\n  TAG='%s' DESCRIPTOR='%s' FECHA=%02u/%02u/%u", c.tag, c.descriptor, c.day, c.month, c.year); break; }
    case 14: { Cmd14 c; if (decode_cmd14(p, n, c)) o.f("\n  sensor S/N=%lu limites %.4g..%.4g %s span min %.4g", (unsigned long)c.sensor_serial, c.lower_limit, c.upper_limit, u(c.units), c.min_span); break; }
    case 15: {
      Cmd15 c; if (!decode_cmd15(p, n, c)) break;
      const char* tf = transfer_function_text(c.transfer_fn); const char* al = alarm_selection_text(c.alarm_code);
      const char* wp = write_protect_text(c.write_protect);
      o.f("\n  rango %.4g..%.4g %s, amort. %.3g s, transf. %s, alarma %s, %s", c.lrv, c.urv, u(c.range_units),
          c.damping_s, tf ? tf : "?", al ? al : "?", wp ? wp : "?");
      break;
    }
    case 20: { Cmd20 c; if (decode_cmd20(p, n, c)) o.f("\n  tag largo = '%s'", c.long_tag); break; }
    default: break;
  }
  return o.n;
}

}  // namespace hart

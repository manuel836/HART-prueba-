// sim_device.h — Transmisor HART simulado (esclavo) para las pruebas en PC y la placa virtual.
//
// Responde los comandos universales de lectura 0,1,2,3,12,13,14,15,20 y el 48 (estado
// adicional), y los de escritura 6,17,18,19,22,34,35,36,37,38,40-47,49,59 con sus códigos de
// respuesta. Simula además la salida analógica con error de cero/ganancia para probar el
// ajuste 4-20 mA (cmd 40/45/46).
//
// Variantes (placa virtual, S2):
//   * hart_rev 5 / 6 / 7: el cmd 0 mide 12 / 17 / 22 bytes; HART 5 no tiene TAG largo (20/22).
//   * multidrop: con dirección de sondeo != 0 en HART 5, o loop_current_on = false en HART 6/7,
//     la salida queda fija en 4 mA.
//   * write_protect (rc 7 en escrituras), locked = bloqueo local (rc 16 en escrituras),
//     busy_next = las siguientes N peticiones responden "ocupado" (rc 32).
//   * forced_ma >= 0: la salida analógica real queda en ese valor (p. ej. el transmisor en
//     prueba de lazo desde sus botones); lo usa "sim tx" de la placa virtual.
#pragma once
#include <cmath>
#include <cstring>
#include "../../firmware/hart_diy/src/hart/hart.h"

namespace sim {

struct Device {
  uint8_t  poll = 0; bool loop_current_on = true;
  uint8_t  mfr = 0x26, dev_type = 0x06;     // tipo expandido = 0x2606 (fabricante 0x26)
  uint32_t dev_id = 0x123456;
  uint8_t  hart_rev = 7, preambles = 5, resp_preambles = 5;
  char     tag[9] = "PT-101";
  char     desc[17] = "PRESION VAPOR";
  char     msg[33] = "CALDERA 2 LINEA PRINCIPAL";
  char     long_tag[33] = "PT-101 CALDERA 2 VAPOR";
  uint8_t  day = 23, month = 11, year = 126;   // 2026
  float    pv = 812.5f; uint8_t pv_units = 12;  // kPa
  float    pv_offset = 0.0f;                     // ajuste de cero (cmd 43)
  float    sv = 171.2f; uint8_t sv_units = 32;  // °C
  float    urv = 1000.0f, lrv = 0.0f, damping = 0.4f; uint8_t range_units = 12;
  uint8_t  transfer_fn = 0;
  uint32_t final_assembly = 0, sensor_serial = 0x001234;
  float    sensor_hi = 2000.0f, sensor_lo = -100.0f, min_span = 10.0f;
  uint8_t  write_protect = 0;
  bool     locked = false;                       // bloqueo local (rc 16 en escrituras)
  int      busy_next = 0;                        // siguientes N peticiones -> rc 32 (ocupado)
  uint16_t cfg_counter = 7;
  uint8_t  status = 0x00;                        // byte de estado del equipo (bits 0x40, 0x08...)
  uint8_t  status48[6] = {0, 0, 0, 0, 0, 0};     // estado específico del cmd 48
  bool     fixed = false; float fixed_level = 0;
  float    forced_ma = -1.0f;                    // >= 0: salida analógica forzada (sim tx)
  // Salida analógica real = a*(4 + c_gain*(sp-4) + c_off) + b
  float    dac_a = 1.0031f, dac_b = 0.0150f, c_gain = 1.0f, c_off = 0.0f;
  int      writes_seen = 0;

  float pv_now() const { return pv - pv_offset; }
  bool multidrop() const { return hart_rev >= 6 ? !loop_current_on : poll != 0; }
  float setpoint_ma() const {
    if (fixed) return fixed_level;
    if (multidrop()) return 4.0f;
    float sp = 4.0f + 16.0f * (pv_now() - lrv) / (urv - lrv);
    return std::fmin(20.5f, std::fmax(3.8f, sp));
  }
  float actual_ma() const {
    if (forced_ma >= 0.0f) return forced_ma;
    float sp = setpoint_ma();
    return dac_a * (4.0f + c_gain * (sp - 4.0f) + c_off) + dac_b;
  }
  float percent() const { return (pv_now() - lrv) / (urv - lrv) * 100.0f; }

  bool addressed(const hart::Frame& f) const {
    if (!f.addr.is_long) return (f.addr.b[0] & 0x3F) == poll;
    return (f.addr.b[0] & 0x3F) == (mfr & 0x3F) && f.addr.b[1] == dev_type &&
           f.addr.b[2] == (uint8_t)(dev_id >> 16) && f.addr.b[3] == (uint8_t)(dev_id >> 8) &&
           f.addr.b[4] == (uint8_t)dev_id;
  }
  hart::Address long_address(bool primary) const {
    hart::Address a;
    a.is_long = true;
    a.b[0] = (uint8_t)((mfr & 0x3F) | (primary ? 0x80 : 0x00));
    a.b[1] = dev_type;
    a.b[2] = (uint8_t)(dev_id >> 16); a.b[3] = (uint8_t)(dev_id >> 8); a.b[4] = (uint8_t)dev_id;
    return a;
  }
  void config_changed() { cfg_counter++; status |= 0x40; }

  // Construye la respuesta completa (con preámbulos). Devuelve longitud o 0 si no responde.
  size_t respond(const hart::Frame& req, uint8_t* out, size_t max) {
    using namespace hart;
    if (!req.ok() || !req.is_request() || !addressed(req)) return 0;
    uint8_t d[64]; uint8_t n = 0; uint8_t rc = 0;
    const uint8_t* q = req.data; const uint8_t ql = req.byte_count;
    auto reply = [&](uint8_t code) {
      uint8_t st[2] = {code, (uint8_t)(status | (fixed ? 0x08 : 0x00))};
      // En error, la respuesta NO lleva datos (regla HART)
      bool err = classify_rc(req.command, code) == RcClass::ERROR;
      return build_frame(out, max, resp_preambles, FrameType::ACK, req.addr, req.command, d, err ? 0 : n, st);
    };
    if (busy_next > 0) { busy_next--; return reply(32); }
    // El equipo simulado solo "escribe" con las escrituras que implementa; a lo demás
    // (lecturas que no conoce, comandos desconocidos) responde 64, como un equipo real
    bool is_write = is_known_write_command(req.command);
    if (is_write) writes_seen++;
    if (is_write && write_protect) return reply(7);
    if (is_write && locked) return reply(16);
    int el = expected_request_len(req.command, hart_rev);
    if (is_write && el > 0 && ql < el) return reply(5);

    switch (req.command) {
      case 0: {
        d[n++] = 254; d[n++] = mfr; d[n++] = dev_type; d[n++] = preambles; d[n++] = hart_rev;
        d[n++] = 3; d[n++] = 12; d[n++] = (uint8_t)((2 << 3) | 0);
        d[n++] = multidrop() ? 0x00 : 0x00;    // banderas
        d[n++] = (uint8_t)(dev_id >> 16); d[n++] = (uint8_t)(dev_id >> 8); d[n++] = (uint8_t)dev_id;
        if (hart_rev >= 6) {                   // HART 6: bytes 12..16
          d[n++] = resp_preambles; d[n++] = 4; d[n++] = (uint8_t)(cfg_counter >> 8); d[n++] = (uint8_t)cfg_counter;
          d[n++] = 0;
        }
        if (hart_rev >= 7) {                   // HART 7: bytes 17..21
          d[n++] = 0; d[n++] = mfr; d[n++] = 0; d[n++] = mfr; d[n++] = 1;
        }
        break;
      }
      case 1: d[n++] = pv_units; put_be_float(d + n, pv_now()); n += 4; break;
      case 2: put_be_float(d, setpoint_ma()); put_be_float(d + 4, percent()); n = 8; break;
      case 3:
        put_be_float(d, setpoint_ma()); n = 4;
        d[n++] = pv_units; put_be_float(d + n, pv_now()); n += 4;
        d[n++] = sv_units; put_be_float(d + n, sv); n += 4;
        break;
      case 12: pack_ascii(msg, d, 24); n = 24; break;
      case 13: pack_ascii(tag, d, 6); pack_ascii(desc, d + 6, 12); d[18] = day; d[19] = month; d[20] = year; n = 21; break;
      case 14: d[0] = (uint8_t)(sensor_serial >> 16); d[1] = (uint8_t)(sensor_serial >> 8); d[2] = (uint8_t)sensor_serial;
               d[3] = range_units; put_be_float(d + 4, sensor_hi); put_be_float(d + 8, sensor_lo);
               put_be_float(d + 12, min_span); n = 16; break;
      case 15: d[0] = 0; d[1] = transfer_fn; d[2] = range_units; put_be_float(d + 3, urv); put_be_float(d + 7, lrv);
               put_be_float(d + 11, damping); d[15] = write_protect; d[16] = 250; d[17] = 0; n = 18; break;
      case 16: d[0] = (uint8_t)(final_assembly >> 16); d[1] = (uint8_t)(final_assembly >> 8);
               d[2] = (uint8_t)final_assembly; n = 3; break;
      case 20: if (hart_rev < 6) return reply(64);
               memset(d, 0, 32); memcpy(d, long_tag, strlen(long_tag)); n = 32; break;
      case 48: memcpy(d, status48, 6); n = 6;
               if (hart_rev >= 6) { d[n++] = 0; d[n++] = 0; d[n++] = 0; }   // estado extendido, modo, estándar 0
               break;

      // ------------------------------------------------------- escrituras
      case 6:
        poll = q[0] & 0x3F; loop_current_on = ql >= 2 ? q[1] != 0 : poll == 0;
        if (ql >= 2 && q[1] > 1) return reply(12);
        memcpy(d, q, ql); n = ql; config_changed(); break;
      case 17: { char s[33]; unpack_ascii(q, 24, s); rtrim(s); strcpy(msg, s); memcpy(d, q, 24); n = 24; config_changed(); break; }
      case 18: { char t[9], ds[17]; unpack_ascii(q, 6, t); unpack_ascii(q + 6, 12, ds); rtrim(t); rtrim(ds);
                 strcpy(tag, t); strcpy(desc, ds); day = q[18]; month = q[19]; year = q[20];
                 memcpy(d, q, 21); n = 21; config_changed(); break; }
      case 19: final_assembly = ((uint32_t)q[0] << 16) | (q[1] << 8) | q[2]; memcpy(d, q, 3); n = 3; config_changed(); break;
      case 22: if (hart_rev < 6) return reply(64);
               memset(long_tag, 0, sizeof long_tag); memcpy(long_tag, q, 32); long_tag[32] = 0;
               memcpy(d, q, 32); n = 32; config_changed(); break;
      case 34: { float s = be_float(q); if (s > 32.0f) { s = 32.0f; rc = 8; } damping = s;
                 put_be_float(d, s); n = 4; config_changed(); break; }
      case 35: {
        uint8_t u = q[0]; float hi = be_float(q + 1), lo = be_float(q + 5);
        // acepta las unidades que ya tiene (p. ej. % en un transmisor de flujo) y algunas de presión/temperatura
        if (u != range_units && u != 12 && u != 7 && u != 6 && u != 8 && u != 237 && u != 32 && u != 33) return reply(18);
        if (lo > sensor_hi) return reply(9);
        if (lo < sensor_lo) return reply(10);
        if (hi > sensor_hi) return reply(11);
        if (hi < sensor_lo) return reply(12);
        if (std::fabs(hi - lo) < min_span) rc = 14;
        range_units = u; urv = hi; lrv = lo;
        memcpy(d, q, 9); n = 9; config_changed(); break;
      }
      case 36: if (pv_now() > sensor_hi) return reply(9);
               if (pv_now() <= lrv) return reply(10);
               urv = pv_now(); config_changed(); break;
      case 37: if (pv_now() >= urv) return reply(9);
               if (pv_now() < sensor_lo) return reply(10);
               lrv = pv_now(); config_changed(); break;
      case 38:
        if (hart_rev >= 7) {
          uint16_t c = (uint16_t)((q[0] << 8) | q[1]);
          if (c != cfg_counter) return reply(9);
          d[0] = q[0]; d[1] = q[1]; n = 2;
        }
        status &= (uint8_t)~0x40; break;
      case 40: {
        if (poll != 0 && !loop_current_on) return reply(11);
        float lv = be_float(q);
        if (lv == 0.0f) { fixed = false; fixed_level = 0; }
        else { fixed = true; fixed_level = lv; }
        put_be_float(d, lv); n = 4; break;
      }
      case 41: break;
      case 42: fixed = false; break;
      case 43: pv_offset += pv_now(); config_changed(); break;
      case 44: if (q[0] >= 250) return reply(12);
               pv_units = q[0]; range_units = q[0]; d[0] = q[0]; n = 1; config_changed(); break;
      case 45: case 46: {
        if (!fixed) return reply(9);
        float m = be_float(q);
        if (req.command == 45) c_off += fixed_level - m;          // cero (punto de 4 mA)
        else c_gain += (fixed_level - m) / (fixed_level - 4.0f);  // ganancia (punto de 20 mA)
        put_be_float(d, m); n = 4; config_changed(); break;
      }
      case 47: if (q[0] > 1) return reply(2);
               transfer_fn = q[0]; d[0] = q[0]; n = 1; config_changed(); break;
      case 49: sensor_serial = ((uint32_t)q[0] << 16) | (q[1] << 8) | q[2]; memcpy(d, q, 3); n = 3; config_changed(); break;
      case 59: if (q[0] < 5 || q[0] > 20) return reply(q[0] < 5 ? 4 : 3);
               resp_preambles = q[0]; d[0] = q[0]; n = 1; break;
      default: return reply(64);   // comando no implementado
    }
    return reply(rc);
  }
};

}  // namespace sim

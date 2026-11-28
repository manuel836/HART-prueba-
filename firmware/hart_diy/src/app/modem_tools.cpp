// modem_tools.cpp — ver modem_tools.h
#include "modem_tools.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace app {

static bool parse_u32(const char* s, uint32_t lo, uint32_t hi, uint32_t& out) {
  if (!s || !*s) return false;
  char* end = nullptr;
  unsigned long v = strtoul(s, &end, 10);
  if (*end != '\0' || v < lo || v > hi) return false;
  out = (uint32_t)v;
  return true;
}

void ModemTools::register_commands(Cli& cli) {
  cli.add("fs", "fs", "tasa real del ADC y la que usa el demodulador", cmd_fs_, this);
  cli.add("level", "level [s]", "portadora, pico y piso de ruido (cuentas y mVpp en el lazo)", cmd_level_, this);
  cli.add("cap", "cap <s>", "captura cruda del ADC: #CAPTURE ... #END (hasta 2 s)", cmd_cap_, this);
  cli.add("tone", "tone 1200|2200 <ms>", "tono de prueba en banco (nunca en un lazo vivo)", cmd_tone_, this);
  cli.add("selftest", "selftest [n]", "n tramas propias decodificadas por el propio receptor", cmd_selftest_, this);
}

bool ModemTools::can_start_(bool transmits) {
  if (!transmits) return true;
  if (tone_active_ || op_ == Op::SELFTEST) { con_.write("[modem] ya se esta transmitiendo una prueba (tone o selftest)\n"); return false; }
  if (m_.listen_only()) { con_.write("[modem] modo escucha activo: la placa no transmite (sniff off para salir)\n"); return false; }
  if (m_.busy()) { con_.write("[modem] el maestro HART esta ocupado: espera a que termine (o usa stop)\n"); return false; }
  return true;
}

bool ModemTools::apply_modem(uint8_t dac_center, uint8_t dac_amplitude, uint16_t cd_on, uint16_t cd_off) {
  cd_on_ = cd_on;
  cd_off_ = cd_off;
  return phy_.set_modem(dac_center, dac_amplitude, cd_on, cd_off);
}

bool ModemTools::live_loop_() const {
  if (!loop_ || !meas_ || loop_->powered()) return false;
  hart::LoopMeasurement m;
  return meas_->get(m) && fabsf(m.terminal_v) >= (float)LOOP_LIVE_V;
}

void ModemTools::report_fs() {
  float fs = phy_.adc_rate_hz();
  float err = (fs / (float)HART_ADC_FS_HZ - 1.0f) * 100.0f;
  con_.printf("[modem] ADC: %.1f Hz medidos (nominal %u Hz, %+.2f %%); el demodulador usa esa tasa", fs,
              (unsigned)HART_ADC_FS_HZ, err);
  if (fabsf(err) > 2.0f) con_.write("  AVISO: fuera de +-2 %, el demodulador no lo tolera: revisa el ADC continuo\n");
  else con_.write("\n");
}

bool ModemTools::start_level(uint32_t ms) {
  if (op_ != Op::NONE) { con_.write("[modem] hay una prueba en curso (level o selftest)\n"); return false; }
  op_ = Op::LEVEL;
  t_start_ = now_;
  t_end_ = now_ + ms;
  peak_ = 0;
  floor_acc_ = 0;
  ticks_ = ticks_cd_ = ticks_quiet_ = 0;
  note_activity_();
  return true;
}

bool ModemTools::start_capture(uint32_t ms) {
  if (cap_active_) { con_.write("[modem] ya hay una captura en curso\n"); return false; }
  float fs = phy_.adc_rate_hz();
  uint32_t n = (uint32_t)(fs * (float)ms / 1000.0f + 0.5f);
  if (!phy_.start_capture(n)) {
    con_.write("[modem] esta PHY no entrega muestras del ADC (placa virtual en modo bytes: usa un escenario "
               "analogico; ESP32: el ADC no arranco o falta memoria, prueba 'cap 1' y mira 'esp')\n");
    return false;
  }
  cap_active_ = true;
  cap_n_ = n;
  cap_done_ = 0;
  line_n_ = 0;
  con_.printf("#CAPTURE fs=%.1f n=%lu gpio=%d\n", fs, (unsigned long)n, PIN_HART_RX_ADC);
  note_activity_();
  return true;
}

bool ModemTools::start_tone(uint16_t hz, uint32_t ms) {
  if (!can_start_(true)) return false;
  if (live_loop_()) {
    con_.write("[modem] tone es una prueba de banco: hay voltaje en bornes (lazo vivo) y no se transmite\n");
    return false;
  }
  if (phy_.carrier()) { con_.write("[modem] hay portadora en el lazo: no se transmite el tono\n"); return false; }
  if (!phy_.start_tone(hz, ms)) {
    con_.write("[modem] esta PHY no genera tonos (placa virtual en modo bytes): usa un escenario analogico; "
               "ESP32: el TX no arranco, mira 'esp'\n");
    return false;
  }
  tone_active_ = true;
  t_tone_end_ = now_ + ms;
  con_.printf("[modem] tono de %u Hz por %lu ms (TX_EN en alto solo mientras dura)\n", hz, (unsigned long)ms);
  note_activity_();
  return true;
}

bool ModemTools::start_selftest(uint32_t n) {
  if (op_ != Op::NONE) { con_.write("[modem] hay una prueba en curso (level o selftest)\n"); return false; }
  if (!can_start_(true)) return false;
  op_ = Op::SELFTEST;
  st_n_ = n;
  st_done_ = st_ok_ = st_bad_ = st_none_ = 0;
  st_waiting_ = false;
  t_start_ = now_;
  con_.printf("[modem] autoprueba: %lu tramas propias (cmd 11 de difusion con un TAG que no existe: ningun "
              "equipo responde)...\n", (unsigned long)n);
  note_activity_();
  return true;
}

void ModemTools::stop() {
  if (op_ == Op::SELFTEST && st_waiting_) { m_.cancel(); m_.clear(); }
  op_ = Op::NONE;
}

void ModemTools::capture_tick_() {
  uint16_t buf[64];
  bool drained = false;
  for (int rounds = 0; rounds < 64; rounds++) {   // hasta 4096 muestras por vuelta
    size_t got = phy_.read_capture(buf, 64);
    if (got == 0) { drained = true; break; }
    for (size_t i = 0; i < got; i++) {
      line_[line_n_++] = buf[i];
      if (line_n_ == 16) {
        char out[16 * 6 + 2];
        int k = 0;
        for (int j = 0; j < 16; j++) k += snprintf(out + k, sizeof out - (size_t)k, j ? ",%u" : "%u", line_[j]);
        out[k++] = '\n';
        out[k] = '\0';
        con_.write(out);
        line_n_ = 0;
      }
    }
    cap_done_ += (uint32_t)got;
  }
  if (!drained || phy_.capturing()) return;
  if (line_n_) {
    char out[16 * 6 + 2];
    int k = 0;
    for (int j = 0; j < line_n_; j++) k += snprintf(out + k, sizeof out - (size_t)k, j ? ",%u" : "%u", line_[j]);
    out[k++] = '\n';
    out[k] = '\0';
    con_.write(out);
    line_n_ = 0;
  }
  con_.write("#END\n");
  cap_active_ = false;
}

void ModemTools::tick(uint32_t now) {
  now_ = now;
  if (cap_active_) capture_tick_();
  if (tone_active_ && (int32_t)(now - t_tone_end_) >= 0 && !phy_.tx_busy()) {
    con_.write("[modem] tono terminado (TX_EN abajo)\n");
    tone_active_ = false;
  }
  switch (op_) {
    case Op::NONE:
      return;
    case Op::LEVEL: {
      float a = phy_.carrier_amplitude();
      ticks_++;
      if (phy_.carrier()) { ticks_cd_++; if (a > peak_) peak_ = a; }
      else { ticks_quiet_++; floor_acc_ += a; }
      if ((int32_t)(now - t_end_) < 0) return;
      float s = (float)(now - t_start_) / 1000.0f;
      LevelResult r;
      r.valid = true;
      r.seq = level_.seq + 1;
      r.t = now;
      r.ms = now - t_start_;
      r.carrier_pct = (uint8_t)(ticks_ ? 100u * ticks_cd_ / ticks_ : 0u);
      r.has_peak = ticks_cd_ > 0;
      r.peak_counts = peak_;
      r.has_floor = ticks_quiet_ > 0;
      r.floor_counts = ticks_quiet_ ? (float)(floor_acc_ / ticks_quiet_) : 0.0f;
      r.cd_on = cd_on_;
      r.cd_off = cd_off_;
      level_ = r;
      con_.printf("[modem] nivel (%.1f s): portadora %u %% del tiempo", s, (unsigned)r.carrier_pct);
      if (r.has_peak) con_.printf("; pico %.0f cuentas (~%.0f mVpp en el lazo)", peak_, counts_to_mvpp(peak_));
      else con_.write("; sin portadora");
      if (r.has_floor)
        con_.printf("; piso de ruido %.0f cuentas (~%.0f mVpp)", r.floor_counts, counts_to_mvpp(r.floor_counts));
      con_.printf("; umbrales ON %u / OFF %u cuentas (~%.0f / %.0f mVpp)\n", (unsigned)cd_on_, (unsigned)cd_off_,
                  counts_to_mvpp(cd_on_), counts_to_mvpp(cd_off_));
      op_ = Op::NONE;
      return;
    }
    case Op::SELFTEST:
      if (st_waiting_) {
        if (!m_.done()) return;
        HartMaster::Result r = m_.result();
        m_.clear();
        st_waiting_ = false;
        st_done_++;
        if (r == HartMaster::Result::OK) st_ok_++;
        else if (r == HartMaster::Result::BAD_FRAME) st_bad_++;
        else st_none_++;
        return;
      }
      if (st_done_ >= st_n_) {
        con_.printf("[modem] selftest: %lu/%lu ecos correctos (%lu con errores, %lu sin eco) en %.1f s\n",
                    (unsigned long)st_ok_, (unsigned long)st_n_, (unsigned long)st_bad_, (unsigned long)st_none_,
                    (float)(now - t_start_) / 1000.0f);
        if (st_ok_ != st_n_)
          con_.write("[modem] revisa la amplitud de TX, la resistencia de 250 ohm entre LAZO+ y LAZO- y 'fs'\n");
        op_ = Op::NONE;
        return;
      }
      if (m_.listen_only()) { con_.write("[modem] selftest cancelado: se activo el modo escucha\n"); op_ = Op::NONE; return; }
      if (!m_.busy() && m_.echo_test()) st_waiting_ = true;
      return;
  }
}

// --------------------------------------------------------------- comandos
void ModemTools::cmd_fs_(void* ctx, int argc, char** argv) {
  (void)argc; (void)argv;
  ModemTools& t = *static_cast<ModemTools*>(ctx);
  t.note_activity_();
  t.report_fs();
}

void ModemTools::cmd_level_(void* ctx, int argc, char** argv) {
  ModemTools& t = *static_cast<ModemTools*>(ctx);
  t.note_activity_();
  uint32_t s = 1;
  if (argc >= 2 && !parse_u32(argv[1], 1, 10, s)) { t.con_.write("uso: level [s]   (1 a 10 s)\n"); return; }
  t.start_level(s * 1000u);
}

void ModemTools::cmd_cap_(void* ctx, int argc, char** argv) {
  ModemTools& t = *static_cast<ModemTools*>(ctx);
  t.note_activity_();
  uint32_t s = 0;
  if (argc < 2 || !parse_u32(argv[1], 1, 2, s)) { t.con_.write("uso: cap <s>   (1 o 2 s)\n"); return; }
  t.start_capture(s * 1000u);
}

void ModemTools::cmd_tone_(void* ctx, int argc, char** argv) {
  ModemTools& t = *static_cast<ModemTools*>(ctx);
  t.note_activity_();
  uint32_t hz = 0, ms = 0;
  if (argc < 3 || !parse_u32(argv[1], 1200, 2200, hz) || (hz != 1200 && hz != 2200) || !parse_u32(argv[2], 1, 10000, ms)) {
    t.con_.write("uso: tone 1200|2200 <ms>   (hasta 10000 ms)\n");
    return;
  }
  t.start_tone((uint16_t)hz, ms);
}

void ModemTools::cmd_selftest_(void* ctx, int argc, char** argv) {
  ModemTools& t = *static_cast<ModemTools*>(ctx);
  t.note_activity_();
  uint32_t n = 100;
  if (argc >= 2 && !parse_u32(argv[1], 1, 1000, n)) { t.con_.write("uso: selftest [n]   (1 a 1000; 100 por defecto)\n"); return; }
  t.start_selftest(n);
}

}  // namespace app

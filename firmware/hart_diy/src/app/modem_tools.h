// modem_tools.h — Pruebas del módem HART (capa física), las mismas en el ESP32 y en la
// placa virtual (modo analógico):
//
//   fs                    tasa REAL del ADC y la que usa el demodulador (tolera ±2 %)
//   level [s]             portadora, pico y piso de ruido en cuentas y en mVpp del lazo
//   cap <s>               captura cruda del ADC: #CAPTURE fs=<Hz> n=<N> ... #END
//                         (para tools/hart_decode y tools/analyze_capture.py)
//   tone 1200|2200 <ms>   tono de prueba (solo en banco: nunca en un lazo vivo)
//   selftest [n]          n tramas propias decodificadas por el propio receptor (eco)
//
// Nada de esto transmite en modo escucha, ni con portadora en el lazo.
#pragma once
#include "../hal/console.h"
#include "../hal/hart_phy.h"
#include "../hart/loop_power.h"
#include "cli.h"
#include "hart_master.h"
#include "meas.h"

namespace app {

class ModemTools {
public:
  typedef void (*ActivityFn)(void* ctx);

  ModemTools(HartMaster& master, hal::HartPhy& phy, hal::Console& con) : m_(master), phy_(phy), con_(con) {}
  void set_loop_context(const Meas* meas, const hart::LoopPower* loop) { meas_ = meas; loop_ = loop; }
  void set_activity_callback(ActivityFn fn, void* ctx) { activity_ = fn; activity_ctx_ = ctx; }
  void register_commands(Cli& cli);
  void tick(uint32_t now);
  bool busy() const { return op_ != Op::NONE || cap_active_ || tone_active_; }
  bool level_running() const { return op_ == Op::LEVEL; }
  float carrier_amplitude() const { return phy_.carrier_amplitude(); }   // cuentas pico, ahora

  // Ajustes del módem (S4): los pasa a la PHY y guarda los umbrales para 'level'.
  // false si la PHY no los usa (modo bytes): se guardan igual.
  bool apply_modem(uint8_t dac_center, uint8_t dac_amplitude, uint16_t cd_on, uint16_t cd_off);
  uint16_t cd_on() const { return cd_on_; }
  uint16_t cd_off() const { return cd_off_; }

  // Último resultado de 'level' (para la API)
  struct LevelResult {
    bool     valid = false;
    uint32_t seq = 0, t = 0, ms = 0;
    uint8_t  carrier_pct = 0;
    bool     has_peak = false, has_floor = false;
    float    peak_counts = 0, floor_counts = 0;
    uint16_t cd_on = 0, cd_off = 0;
  };
  const LevelResult& last_level() const { return level_; }

  // Para pruebas y para la API
  bool start_level(uint32_t ms);
  bool start_capture(uint32_t ms);
  bool start_tone(uint16_t hz, uint32_t ms);
  bool start_selftest(uint32_t n);
  void report_fs();
  void stop();

  // Conversión de amplitud (cuentas pico del ADC) a mVpp en el lazo (CLAUDE.md §3)
  static float counts_to_mvpp(float counts) { return counts / 1.65f; }

private:
  // level y selftest son una operación a la vez; el tono y la captura corren aparte (así se
  // puede medir el tono con level, o capturar mientras corre una autoprueba o un scan)
  enum class Op : uint8_t { NONE, LEVEL, SELFTEST };
  bool can_start_(bool transmits);
  bool live_loop_() const;
  void note_activity_() { if (activity_) activity_(activity_ctx_); }
  void capture_tick_();

  static void cmd_fs_(void* ctx, int argc, char** argv);
  static void cmd_level_(void* ctx, int argc, char** argv);
  static void cmd_cap_(void* ctx, int argc, char** argv);
  static void cmd_tone_(void* ctx, int argc, char** argv);
  static void cmd_selftest_(void* ctx, int argc, char** argv);

  HartMaster& m_;
  hal::HartPhy& phy_;
  hal::Console& con_;
  const Meas* meas_ = nullptr;
  const hart::LoopPower* loop_ = nullptr;
  ActivityFn activity_ = nullptr;
  void* activity_ctx_ = nullptr;

  Op op_ = Op::NONE;
  uint32_t now_ = 0, t_start_ = 0, t_end_ = 0, t_tone_end_ = 0;
  // level
  float peak_ = 0, floor_ = 0;
  uint32_t ticks_ = 0, ticks_cd_ = 0, ticks_quiet_ = 0;
  double floor_acc_ = 0;
  // tono
  bool tone_active_ = false;
  // cap (puede correr junto con level/tone/selftest y con las operaciones HART)
  bool cap_active_ = false;
  uint32_t cap_n_ = 0, cap_done_ = 0;
  uint16_t line_[16];
  uint8_t line_n_ = 0;
  // umbrales vigentes y último nivel
  uint16_t cd_on_ = HART_CD_ON_COUNTS, cd_off_ = HART_CD_OFF_COUNTS;
  LevelResult level_;
  // selftest
  uint32_t st_n_ = 0, st_done_ = 0, st_ok_ = 0, st_bad_ = 0, st_none_ = 0;
  bool st_waiting_ = false;
};

}  // namespace app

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
  // selftest
  uint32_t st_n_ = 0, st_done_ = 0, st_ok_ = 0, st_bad_ = 0, st_none_ = 0;
  bool st_waiting_ = false;
};

}  // namespace app

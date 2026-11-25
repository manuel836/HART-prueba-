// hart_service.h — Operaciones HART de lectura sobre HartMaster (sin bloquear) y sus
// comandos de CLI. La misma lógica la usará la API web (S3).
//
//   scan [max]            busca equipos en las direcciones 0..max (por defecto solo la 0)
//   info [dir]            identificación, TAG, descriptor, rango, mensaje, sensor
//   pv [dir]              PV, corriente y % del equipo contra la medición de la placa
//   status [dir]          estado adicional (cmd 48)
//   raw <dir> <cmd> [hex] solo LECTURAS conocidas; cualquier otra cosa se rechaza
//   bench <n> [dir]       n lecturas del cmd 3 seguidas: porcentaje de éxito
//   sniff on|off          modo escucha: muestra todas las tramas y NO transmite
//   stats / stop          estadísticas del maestro / cancela la operación en curso
#pragma once
#include "../hal/clock.h"
#include "../hal/console.h"
#include "../hart/loop_power.h"
#include "cli.h"
#include "device_cache.h"
#include "hart_master.h"
#include "meas.h"

namespace app {

class HartService {
public:
  typedef void (*ActivityFn)(void* ctx);

  HartService(HartMaster& master, DeviceCache& cache, hal::Console& con)
      : m_(master), cache_(cache), con_(con) {}

  // Contexto opcional para comparar la corriente y dar pistas cuando nadie responde
  void set_loop_context(const Meas* meas, const hart::LoopPower* loop) { meas_ = meas; loop_ = loop; }
  void set_activity_callback(ActivityFn fn, void* ctx) { activity_ = fn; activity_ctx_ = ctx; }
  void register_commands(Cli& cli);
  void tick(uint32_t now);

  bool busy() const { return op_ != Op::NONE; }
  bool sniffing() const { return m_.listen_only(); }
  const DeviceCache& cache() const { return cache_; }

  // Para pruebas y para la API: arrancar operaciones sin pasar por la CLI
  bool start_scan(uint8_t max_poll);
  bool start_info(uint8_t poll);
  bool start_pv(uint8_t poll);
  bool start_status(uint8_t poll);
  bool start_raw(uint8_t poll, uint8_t cmd, const uint8_t* data, uint8_t n);
  bool start_bench(uint32_t n, uint8_t poll);
  void stop();
  void set_sniff(bool on);

private:
  enum class Op : uint8_t { NONE, SCAN, INFO, PV, STATUS, RAW, BENCH };

  bool can_start_();
  bool begin_(Op op, uint8_t poll);
  void advance_(uint32_t now);
  void on_result_(uint32_t now);
  bool issue_(uint8_t cmd, bool use_long, const uint8_t* data = nullptr, uint8_t n = 0);
  void finish_();
  bool store_(DeviceInfo& d, uint8_t cmd, const hart::Frame& f);
  void report_found_(const DeviceInfo& d);
  void report_info_(const DeviceInfo& d);
  void report_pv_(const DeviceInfo& d);
  void report_failure_(uint8_t cmd);
  void hint_no_device_();
  const char* tag_of_(const DeviceInfo& d) const;
  uint8_t default_poll_() const;
  void note_activity_() { if (activity_) activity_(activity_ctx_); }

  static void on_frame_(void* ctx, const hart::Frame& f, bool own_echo, uint32_t now);
  static void cmd_scan_(void* ctx, int argc, char** argv);
  static void cmd_info_(void* ctx, int argc, char** argv);
  static void cmd_pv_(void* ctx, int argc, char** argv);
  static void cmd_status_(void* ctx, int argc, char** argv);
  static void cmd_raw_(void* ctx, int argc, char** argv);
  static void cmd_bench_(void* ctx, int argc, char** argv);
  static void cmd_sniff_(void* ctx, int argc, char** argv);
  static void cmd_stats_(void* ctx, int argc, char** argv);
  static void cmd_stop_(void* ctx, int argc, char** argv);

  HartMaster& m_;
  DeviceCache& cache_;
  hal::Console& con_;
  const Meas* meas_ = nullptr;
  const hart::LoopPower* loop_ = nullptr;
  ActivityFn activity_ = nullptr;
  void* activity_ctx_ = nullptr;
  bool listener_set_ = false;

  // Operación en curso
  Op op_ = Op::NONE;
  bool waiting_ = false;       // hay una petición en el maestro
  uint8_t cur_cmd_ = 0;
  uint8_t poll_ = 0, poll_end_ = 0;
  uint8_t step_ = 0;           // índice dentro de la lista de comandos de la operación
  bool identified_ = false;    // ya hay cmd 0 de este equipo
  int found_ = 0;
  uint8_t raw_cmd_ = 0, raw_data_[32] = {}, raw_n_ = 0;
  uint32_t bench_n_ = 0, bench_done_ = 0, bench_ok_ = 0, bench_first_ = 0, bench_retries_ = 0;
  uint32_t bench_fail_[8] = {};
  uint32_t t_start_ = 0, now_ = 0;
};

}  // namespace app

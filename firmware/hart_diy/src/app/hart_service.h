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
//
// Para la web (S3) hay además una LECTURA EN VIVO (start_live): mientras la página la siga
// pidiendo (cada < HART_LIVE_LEASE_MS) lee sin parar al equipo elegido. Usa sobre todo el
// cmd 1 (la respuesta más corta: solo la PV) para refrescar la PV más de 2 veces por segundo,
// y cada HART_LIVE_CMD3_MS un cmd 3 (corriente y SV/TV/QV) y cada HART_LIVE_CMD2_MS un cmd 2
// (% del rango). No imprime cada lectura; solo cuando el equipo deja de responder o vuelve.
// Cualquier otra operación (scan, info, pv...) la interrumpe sin aviso.
#pragma once
#include "../hal/clock.h"
#include "../hal/console.h"
#include "../hart/loop_power.h"
#include "cli.h"
#include "device_cache.h"
#include "hart_master.h"
#include "line_log.h"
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
  uint8_t current_poll() const { return poll_; }   // la dirección de la operación en curso
  // Sin operación y sin una trama de la lectura en vivo en el aire (S5: antes de escribir)
  bool idle() const { return op_ == Op::NONE && !stale_; }
  // S5: una escritura confirmada pide el maestro. La lectura en vivo cede (sin cortar la
  // trama en el aire); otra operación no: false.
  bool yield_for_write();
  // S5: guarda en la caché una respuesta que leyó otro (la relectura después de escribir)
  bool store_response(uint8_t poll, uint8_t cmd, const hart::Frame& f);
  const DeviceCache& cache() const { return cache_; }
  const HartMaster& master() const { return m_; }
  const char* op_name() const;             // "scan", "info", "pv", ..., "live"; "" si no hay
  bool scanning(uint8_t& cur, uint8_t& last) const;
  const char* last_message() const { return msg_; }   // resumen de la última operación (o "")
  uint32_t message_seq() const { return msg_seq_; }

  // Todas las tramas que se oyen en el lazo, descritas (para el panel de escucha de la web)
  void set_frame_log(LineLog* log) { frames_ = log; }

  // Para pruebas y para la API: arrancar operaciones sin pasar por la CLI
  bool start_scan(uint8_t max_poll);
  bool start_info(uint8_t poll);
  bool start_pv(uint8_t poll);
  bool start_status(uint8_t poll);
  bool start_raw(uint8_t poll, uint8_t cmd, const uint8_t* data, uint8_t n);
  bool start_bench(uint32_t n, uint8_t poll);
  void stop();
  void set_sniff(bool on);

  // Lectura en vivo (la web): empieza o renueva el permiso. false si el equipo no está en
  // la caché (escanea primero), en modo escucha, o si hay otra operación que no es en vivo.
  bool start_live(uint8_t poll);
  bool live() const { return op_ == Op::LIVE; }
  struct LiveStats {
    uint8_t  poll = 0;
    uint32_t reads = 0, ok = 0, fails_in_row = 0;
    uint32_t t_start = 0;
    char     last_error[96] = {0};      // "" si la última lectura salió bien
    uint32_t pv_t[8] = {0};             // instantes de las últimas actualizaciones de la PV
    uint8_t  pv_n = 0, pv_i = 0;
    float rate_hz() const;              // actualizaciones de la PV por segundo (recientes)
  };
  const LiveStats& live_stats() const { return live_; }
  // Pista para cuando nadie responde (la misma que imprime la CLI)
  const char* hint_no_device() const;

private:
  enum class Op : uint8_t { NONE, SCAN, INFO, PV, STATUS, RAW, BENCH, LIVE };

  bool can_start_();
  bool begin_(Op op, uint8_t poll);
  void advance_(uint32_t now);
  void on_result_(uint32_t now);
  bool issue_(uint8_t cmd, bool use_long, const uint8_t* data = nullptr, uint8_t n = 0, bool once_on_silence = false);
  void finish_();
  void end_live_();
  void live_result_(HartMaster::Result r, const hart::Frame& f);
  void set_msg_(const char* fmt, ...) __attribute__((format(printf, 2, 3)));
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
  // En vivo
  LiveStats live_;
  uint32_t live_until_ = 0;
  static const uint32_t LIVE_REPORT_AFTER = 2;   // fallas seguidas antes de avisar en la consola
  bool stale_ = false;                      // queda en el aire una trama de la lectura en vivo
  uint8_t stale_poll_ = 0, stale_cmd_ = 0;
  // Para la web
  LineLog* frames_ = nullptr;
  char msg_[200] = {0};
  uint32_t msg_seq_ = 0;
};

}  // namespace app

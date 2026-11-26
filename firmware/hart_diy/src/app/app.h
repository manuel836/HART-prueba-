// app.h — La aplicación portable: arma medición, alimentación del lazo, interruptores
// y CLI sobre las interfaces de src/hal/. La MISMA App corre en el ESP32 (S6) y en la
// placa virtual de sim/. Avanza con tick(); nunca usa delay().
//
// S1: meas, power on|off, cal ma|v (2 puntos), DIP ESCRITURA con antirrebote,
//     LoopPower::poll() cada 100 ms y apagado automático tras LOOP_AUTO_OFF_MIN sin uso.
// S2: attach_hart() conecta el maestro HART (scan, info, pv, status, raw, bench, sniff,
//     stats, stop) y attach_modem() las pruebas del módem (fs, level, cap, tone,
//     selftest). El LED de la DevKit sigue a la portadora.
// S3: request_mode() es el ÚNICO camino para cambiar de modo, para la CLI y para la web;
//     last_loop_event() guarda el último aviso del lazo para mostrarlo tal cual.
#pragma once
#include "../../config.h"
#include "../hal/board_io.h"
#include "../hal/clock.h"
#include "../hal/console.h"
#include "../hal/kv_store.h"
#include "../hal/meas_io.h"
#include "../hart/loop_power.h"
#include "cli.h"
#include "loop_power_io.h"
#include "meas.h"
#include "write_switch.h"
#include "hart_master.h"
#include "hart_service.h"
#include "modem_tools.h"

namespace app {

struct AppConfig {
  hart::LoopPower::Config loop;
  Meas::Config meas;
  hart::MeasCal cal;               // valores nominales de la placa (shunt y divisor)
  uint32_t poll_ms = 100;          // LoopPower::poll()
  uint32_t auto_off_ms = 30u * 60u * 1000u;
  uint32_t debounce_ms = 50;       // DIP ESCRITURA
  uint16_t cal_samples = 16;       // lecturas que se promedian por punto de calibración
  uint32_t cal_wait_ms = 10u * 60u * 1000u;   // tiempo máximo para mandar 'cal sig'
};
AppConfig default_app_config();    // valores de config.h

class App {
public:
  App(hal::BoardIO& board, hal::MeasIO& meas_io, hal::Clock& clock, hal::KvStore& kv,
      hal::Console& con, const AppConfig& cfg = default_app_config());

  void begin();                    // llamar PRIMERO: K1 abierto, carga la calibración
  // Conecta el maestro HART (antes o después de begin()). El dueño de los objetos es quien llama.
  void attach_hart(HartMaster& master, HartService& service);
  // Pruebas del módem (fs, level, cap, tone, selftest); requiere attach_hart() antes.
  void attach_modem(ModemTools& tools);
  void tick();                     // llamar seguido (cada 1–5 ms)

  Cli& cli() { return cli_; }
  const Meas& meas() const { return meas_; }
  const hart::LoopPower& loop() const { return loop_; }
  bool write_switch_on() const { return wsw_.on(); }
  bool relay_commanded() const { return lpio_.relay(); }
  bool calibrating() const { return cal_.kind != CalKind::NO_CAL; }
  void note_activity() { t_activity_ = clock_.now_ms(); }   // reinicia el apagado automático
  HartService* hart() { return hart_svc_; }
  const AppConfig& config() const { return cfg_; }
  uint32_t now_ms() const { return clock_.now_ms(); }

  // Cambio de modo con los enclavamientos de hart::LoopPower (CLI 'power' y POST /api/power).
  // ALIMENTAR: accepted = false si se negó (ev dice por qué; K1 sigue abierto). Si se aceptó,
  // K1 se cerró y LoopPower verifica el lazo durante settle_ms (el resultado llega como evento).
  struct ModeReply {
    bool accepted = false;
    bool already = false;          // ya estaba en ese modo
    hart::LoopEvent ev = hart::LoopEvent::NONE;
  };
  ModeReply request_mode(bool power);

  struct LoopEventRecord { hart::LoopEvent ev = hart::LoopEvent::NONE; uint32_t t = 0; uint32_t seq = 0; };
  const LoopEventRecord& last_loop_event() const { return last_ev_; }
  // ms que faltan para el apagado automático (0 si no está alimentando o si está desactivado)
  uint32_t auto_off_remaining_ms() const;

private:
  enum class CalKind : uint8_t { NO_CAL, CURRENT, VOLTAGE };
  enum class CalStep : uint8_t { CAPTURE_1, WAIT_USER, CAPTURE_2 };
  struct CalRun {
    CalKind kind = CalKind::NO_CAL;
    CalStep step = CalStep::CAPTURE_1;
    float ref1 = 0, ref2 = 0, raw1 = 0;
    double acc = 0;
    uint16_t n = 0;
    uint32_t seq = 0, t = 0;
  };

  void report_(hart::LoopEvent ev);
  void cal_tick_(uint32_t now);
  void cal_start_capture_(uint32_t now);
  void cal_finish_(float raw2);
  void cal_abort_(const char* why);
  const char* unit_() const { return cal_.kind == CalKind::CURRENT ? "mA" : "V"; }

  static void cmd_meas_(void* ctx, int argc, char** argv);
  static void cmd_power_(void* ctx, int argc, char** argv);
  static void cmd_cal_(void* ctx, int argc, char** argv);
  static void on_hart_activity_(void* ctx) { static_cast<App*>(ctx)->note_activity(); }

  hal::BoardIO& board_;
  hal::Clock& clock_;
  hal::KvStore& kv_;
  hal::Console& con_;
  AppConfig cfg_;
  Meas meas_;
  BoardLoopPowerIO lpio_;
  hart::LoopPower loop_;
  WriteSwitch wsw_;
  Cli cli_;
  CalRun cal_;
  HartMaster* hart_master_ = nullptr;
  HartService* hart_svc_ = nullptr;
  ModemTools* modem_ = nullptr;
  bool hart_cmds_ = false, modem_cmds_ = false;
  uint32_t t_poll_ = 0, t_activity_ = 0;
  LoopEventRecord last_ev_;
  bool begun_ = false;
};

}  // namespace app

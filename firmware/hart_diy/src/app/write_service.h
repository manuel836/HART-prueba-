// write_service.h — Escritura HART con candados (S5). El ÚNICO camino por el que sale una
// escritura al lazo, para la CLI y para la web (CLAUDE.md §2.1, §2.2 y §2.3):
//
//   1. prepare(): arma la petición con los req_*() del núcleo (hart_write.h), arma el
//      GuardContext con lo REAL (HART_ALLOW_WRITES, DIP ESCRITURA, equipo identificado con
//      cmd 0 + 15 en esta sesión, protección, modo del lazo, "lazo en manual / bypass",
//      modo experto) y llama a hart::WriteSession::prepare(), que pasa hart::check_write().
//      Devuelve un token y el antes -> después.
//   2. commit(token): hart::WriteSession::commit() vuelve a pasar check_write() con el
//      contexto de ESE momento (si apagaron el DIP o cambió el equipo, no sale), mismo
//      equipo y < 30 s.
//   3. El maestro queda reservado; la escritura sale por HartMaster::request_write_() (solo
//      WriteService puede llamarla). classify_rc() + echo_matches(); después se RELEE
//      y se muestra antes / después / releído. Todo queda en la bitácora ([escritura] ...).
//
// S5b — salida 4-20 mA y modo experto:
//   * corriente <mA> (cmd 40): queda en corriente fija con hart::FixedCurrentWatchdog. Sale
//     (cmd 40 con 0 mA) con 'salir', al cerrar la página o perder la conexión con ella (si se
//     pidió desde la página), tras HART_FIXED_CURRENT_IDLE_MS sin uso o si falla el lazo. La
//     salida usa la autorización con la que se ENTRÓ (aunque después apaguen el DIP): nunca
//     se deja un transmisor clavado en un valor que ve el DCS. Esa autorización no sirve para
//     ninguna otra escritura.
//   * prueba_lazo y ajuste_ma: hart::run_loop_check() y hart::run_current_trim() TAL CUAL
//     (ya salen de corriente fija en todos los caminos), en un hal::Worker a pasos. Cada
//     petición que arman pasa por check_write() con el contexto de ese momento (la salida,
//     con el de la entrada). La corriente real la da la placa (ADS1115) o el usuario teclea
//     la de su multímetro ('medido <mA>').
//   * experto: direccion (cmd 6), reset (cmd 42) y crudo <cmd> <hex> (lo que el firmware no
//     sabe armar: específicos 128..253, 254/255 y desconocidos). check_write() exige el modo
//     experto; en modo LAZO también el bypass.
//
//   CLI:  wr <dir> <campo> <valor...> [bypass] [experto] [placa|multimetro]
//         confirmar <token> | cancelar | salir | medido <mA>
//
// No cambia la lógica de src/hart/: solo la usa.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "../hal/console.h"
#include "../hal/worker.h"
#include "../hart/hart.h"
#include "cli.h"
#include "device_cache.h"
#include "hart_master.h"
#include "hart_service.h"

namespace app {

class App;

enum class WriteField : uint8_t {
  TAG, DESCRIPTOR, DATE, MESSAGE, LONG_TAG, FINAL_ASSEMBLY,
  RANGE, URV_NOW, LRV_NOW, UNITS, DAMPING, TRANSFER_FN, ZERO,
  FIXED_CURRENT, LOOP_TEST, CURRENT_TRIM,     // S5b: salida 4-20 mA (cmd 40, 45, 46)
  POLL_ADDRESS, DEVICE_RESET, RAW,            // S5b: modo experto (cmd 6, 42, crudo)
  COUNT
};
const char* write_field_name(WriteField f);           // "tag", "rango", "corriente", ...
bool write_field_parse(const char* s, WriteField& f);
// Código HART de unidades a partir del texto ("kPa", "degC", "%"...). false si no existe.
bool unit_code_from_text(const char* s, uint8_t& code);

// De dónde sale la corriente real en la prueba de lazo y el ajuste 4-20 mA
enum class MeasSource : uint8_t { AUTO, BOARD, METER };
const char* meas_source_name(MeasSource s);            // "auto", "placa", "multimetro"

struct WriteOptions {
  bool bypass = false;                  // "lazo en manual / bypass autorizado" (modo LAZO)
  bool expert = false;                  // modo experto (cmd 6, 42 y lo que el firmware no sabe armar)
  MeasSource meas = MeasSource::AUTO;   // AUTO: la placa si la corriente pasa por su shunt
  bool web = false;                     // la pidió la página (si se pierde, sale de corriente fija)
};

class WriteService {
public:
  // OPERATING: prueba de lazo o ajuste corriendo en el trabajador
  enum class State : uint8_t { IDLE, PENDING, WAIT_BUS, SENDING, REREAD_WAIT, REREAD, DONE, OPERATING };

  static const uint8_t MAX_POINTS = 8;

  struct Pending {
    uint8_t poll = 0;
    WriteField field = WriteField::TAG;
    hart::WriteRequest req;               // la (primera) petición que autorizó WriteSession
    WriteOptions opt;
    uint16_t token = 0;
    uint32_t t0 = 0, device_id = 0;
    char tag[9] = {0};
    char before[128] = {0}, after[200] = {0};
    // prueba de lazo
    float points[MAX_POINTS] = {0};
    uint8_t npoints = 0;
    uint32_t hold_ms = 0;
  };
  struct Result {
    bool valid = false;
    uint32_t seq = 0;
    uint8_t poll = 0, cmd = 0, rc = 0;
    WriteField field = WriteField::TAG;
    bool sent = false;            // la trama salió al lazo
    bool answered = false;        // el equipo respondió
    bool ok = false;              // escrito (OK o aviso) y eco correcto / operación completa
    bool echo_ok = false, verified = false;
    hart::RcClass cls = hart::RcClass::OK;
    char tag[9] = {0};
    char before[128] = {0}, after[200] = {0}, reread[128] = {0};
    char text[320] = {0};
    char resp_hex[100] = {0};     // crudo: los datos de la respuesta en hexadecimal
    // S5b
    MeasSource meas = MeasSource::AUTO;
    hart::LoopCheckPoint points[MAX_POINTS];
    uint8_t npoints = 0;
    hart::TrimResult trim;
    bool fixed_exit_ok = true;    // la operación dejó al equipo fuera de corriente fija
  };
  // Corriente fija vigente (cmd 40 con un valor != 0 aceptado por el equipo)
  struct Fixed {
    bool active = false;
    uint8_t poll = 0;
    hart::Address addr;
    uint32_t device_id = 0;
    char tag[9] = {0};
    float ma = 0;
    bool web = false;             // la pidió la página
    bool powered_by_us = false;   // ALIMENTAR al entrar: si se corta, el transmisor se apaga
    uint32_t t0 = 0;
    hart::GuardContext ctx;       // la autorización con la que se entró: SOLO para salir
  };
  struct OpStatus {
    bool running = false;
    bool waiting_reading = false; // espera 'medido <mA>' (multímetro)
    float level_ma = 0;           // último punto fijado
    char note[120] = {0};         // último aviso del procedimiento
  };

  WriteService(App& app, HartMaster& master, HartService& svc, DeviceCache& cache, hal::Console& con)
      : app_(app), m_(master), svc_(svc), cache_(cache), con_(con), io_(*this) {}
  ~WriteService();
  WriteService(const WriteService&) = delete;
  WriteService& operator=(const WriteService&) = delete;

  // Sin trabajador no hay prueba de lazo ni ajuste (lo demás funciona igual)
  void attach_worker(hal::Worker& w) { worker_ = &w; }
  void register_commands(Cli& cli);
  void tick(uint32_t now);

  // Paso 1. value en texto, igual que en la CLI. false: why con el porqué (guard_text() tal
  // cual si fue un candado) y guard con el código (BAD_ARGUMENT si el dato no sirve).
  bool prepare(uint8_t poll, WriteField f, const char* value, const WriteOptions& opt, hart::GuardResult& guard,
               char* why, size_t n);
  // Paso 2. true: la escritura quedó en camino (el resultado llega en last()).
  bool commit(uint16_t token, hart::GuardResult& guard, char* why, size_t n);
  bool cancel();                    // false si no había nada pendiente

  // S5b
  // 'salir': sale de corriente fija o interrumpe la prueba de lazo / el ajuste (que salen solos).
  // false si no había nada que hacer.
  bool request_exit(const char* reason);
  // Lectura del multímetro tecleada ('medido <mA>'). false + why si no se esperaba o no sirve.
  bool reading(float ma, char* why, size_t n);
  // La página sigue abierta (cada petición a la API)
  void web_alive(uint32_t now) { t_web_ = now; web_seen_ = true; }
  const Fixed& fixed() const { return fixed_; }
  uint32_t fixed_idle_left_ms() const;            // hasta la salida automática por inactividad
  bool exiting() const { return exit_reason_[0] != '\0' || exit_st_ != ExitSt::NONE; }
  OpStatus op_status() const;

  State state() const { return state_; }
  bool busy() const {
    return state_ == State::WAIT_BUS || state_ == State::SENDING || state_ == State::REREAD_WAIT ||
           state_ == State::REREAD || state_ == State::OPERATING;
  }
  const Pending& pending() const { return pend_; }
  uint32_t pending_left_ms() const;
  const Result& last() const { return res_; }

private:
  // ---- el trabajador ve al ESP32 a través de esta TrimIO (corre DENTRO de resume()) ----
  class OpIO : public hart::TrimIO {
  public:
    explicit OpIO(WriteService& w) : w_(w) {}
    bool transact(const hart::WriteRequest& q, hart::Frame& r) override { return w_.op_transact_(q, r); }
    bool measure_ma(float& ma) override { return w_.op_measure_(ma); }
    void wait_ms(uint32_t ms) override { w_.op_wait_ms_(ms); }
    void report(const char* msg) override { w_.op_report_(msg); }
  private:
    WriteService& w_;
  };
  enum class OpWait : uint8_t { NONE, TX, TIME, USER };
  enum class ExitSt : uint8_t { NONE, SENDING, REREAD };

  bool build_(const DeviceInfo& d, WriteField f, const char* value, const WriteOptions& opt, Pending& p,
              char* why, size_t n);
  bool build_output_(const DeviceInfo& d, WriteField f, const char* v, Pending& p, char* why, size_t n);
  bool build_expert_(const DeviceInfo& d, WriteField f, const char* v, Pending& p, char* why, size_t n);
  hart::GuardContext ctx_(const DeviceInfo* d, const WriteOptions& opt) const;
  MeasSource resolve_meas_(MeasSource s) const;
  uint8_t reread_cmd_(WriteField f) const;
  hart::Address reread_addr_(const DeviceInfo& d) const;
  uint32_t reread_delay_ms_(WriteField f) const;
  void describe_(const DeviceInfo& d, WriteField f, char* out, size_t n) const;
  bool verify_(const DeviceInfo& d) const;
  void step_(uint32_t now);
  void after_write_(uint32_t now);                     // efectos de una escritura aceptada
  void finish_(const char* fmt, ...) __attribute__((format(printf, 2, 3)));
  void release_();

  // operaciones en el trabajador
  static void op_entry_(void* ctx);
  void op_run_();                                       // trabajador
  bool op_transact_(const hart::WriteRequest& q, hart::Frame& r);   // trabajador
  bool op_measure_(float& ma);                          // trabajador
  void op_wait_ms_(uint32_t ms);                        // trabajador
  void op_report_(const char* msg);                     // trabajador
  void op_tick_(uint32_t now);
  void op_tx_tick_(uint32_t now);
  void op_finish_();
  void op_abort_(const char* reason);
  // corriente fija
  void fixed_entered_(uint8_t poll, const hart::Address& a, uint32_t dev, const char* tag, float ma,
                      const hart::GuardContext& c, bool web, uint32_t now);
  void fixed_exited_(const char* how);
  void fixed_watch_(uint32_t now);
  void touch_fixed_(uint32_t now) { wd_.activity(now); t_fixed_act_ = now; }
  bool web_lost_(uint32_t now) const {
    return web_seen_ && (uint32_t)(now - t_web_) >= (uint32_t)HART_FIXED_CURRENT_WEB_LOST_MS;
  }
  void exit_tick_(uint32_t now);
  static bool is_exit_req_(const hart::WriteRequest& q);

  static void cmd_wr_(void* ctx, int argc, char** argv);
  static void cmd_confirm_(void* ctx, int argc, char** argv);
  static void cmd_cancel_(void* ctx, int argc, char** argv);
  static void cmd_exit_(void* ctx, int argc, char** argv);
  static void cmd_reading_(void* ctx, int argc, char** argv);

  App& app_;
  HartMaster& m_;
  HartService& svc_;
  DeviceCache& cache_;
  hal::Console& con_;
  hal::Worker* worker_ = nullptr;
  OpIO io_;
  hart::WriteSession session_;
  State state_ = State::IDLE;
  Pending pend_;
  hart::WriteRequest out_;        // lo que devolvió WriteSession::commit() (autorizado)
  hart::GuardContext out_ctx_;    // el contexto con el que se autorizó (commit)
  Result res_;
  char fail_[80] = {0};
  bool expired_said_ = false;
  uint32_t now_ = 0, t_state_ = 0, seq_ = 0;

  // trabajador (lo que comparten la App y el trabajador; nunca corren a la vez)
  OpWait op_wait_ = OpWait::NONE;
  hart::WriteRequest op_req_;
  hart::Frame op_resp_;
  bool op_tx_ok_ = false, op_tx_sent_ = false;
  uint32_t op_until_ = 0, op_t_user_ = 0;
  bool op_abort_req_ = false;     // salir / cancelar / se perdió la página: solo sale la salida
  bool op_kill_ = false;          // se destruye el firmware: ya no sale nada
  bool typed_ok_ = false;
  float typed_ma_ = 0, op_level_ = 0;
  char op_note_[120] = {0};
  char op_abort_why_[80] = {0};
  uint8_t op_poll_ = 0;
  hart::Address op_addr_;
  WriteOptions op_opt_;

  // corriente fija
  Fixed fixed_;
  hart::FixedCurrentWatchdog wd_{HART_FIXED_CURRENT_IDLE_MS};
  ExitSt exit_st_ = ExitSt::NONE;
  char exit_reason_[80] = {0};
  uint8_t exit_tries_ = 0, exit_poll_ = 0;
  bool exit_sniff_said_ = false;
  uint32_t exit_retry_at_ = 0, t_fixed_act_ = 0;
  uint32_t t_web_ = 0;
  bool web_seen_ = false;
};

// "libre", "pendiente", "enviando", "releyendo", "listo", "operando" (para la web)
const char* write_state_name(WriteService::State s);

}  // namespace app

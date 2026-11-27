// write_service.h — Escritura HART con candados (S5a). El ÚNICO camino por el que sale una
// escritura al lazo, para la CLI y para la web (CLAUDE.md §2.1 y §2.2):
//
//   1. prepare(): arma la petición con los req_*() del núcleo (hart_write.h), arma el
//      GuardContext con lo REAL (HART_ALLOW_WRITES, DIP ESCRITURA, equipo identificado con
//      cmd 0 + 15 en esta sesión, protección, modo del lazo, "lazo en manual / bypass") y
//      llama a hart::WriteSession::prepare(), que pasa hart::check_write(). Devuelve un
//      token y el antes -> después.
//   2. commit(token): hart::WriteSession::commit() vuelve a pasar check_write() con el
//      contexto de ESE momento (si apagaron el DIP o cambió el equipo, no sale), mismo
//      equipo y < 30 s.
//   3. El maestro queda reservado; la escritura sale por HartMaster::request_write_() (solo
//      WriteService puede llamarla). classify_rc() + echo_matches(); después se RELEE
//      (cmd 13/12/20/16/15/1) y se muestra antes / después / releído. Todo queda en la
//      bitácora ([escritura] ...).
//
//   CLI:  wr <dir> <campo> <valor...> [bypass]   ->  confirmar <token>  |  cancelar
//         campos: tag, descriptor, fecha, mensaje, tag_largo, ensamble, rango, urv_actual,
//                 lrv_actual, unidades, amortiguamiento, funcion, cero
//
// No cambia la lógica de src/hart/: solo la usa. La prueba de lazo, el ajuste 4-20 mA, la
// corriente fija y el modo experto llegan en S5b.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "../hal/console.h"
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
  COUNT
};
const char* write_field_name(WriteField f);           // "tag", "rango", ...
bool write_field_parse(const char* s, WriteField& f);
// Código HART de unidades a partir del texto ("kPa", "degC", "%"...). false si no existe.
bool unit_code_from_text(const char* s, uint8_t& code);

class WriteService {
public:
  enum class State : uint8_t { IDLE, PENDING, WAIT_BUS, SENDING, REREAD, DONE };

  struct Pending {
    uint8_t poll = 0;
    WriteField field = WriteField::TAG;
    hart::WriteRequest req;
    bool bypass = false;
    uint16_t token = 0;
    uint32_t t0 = 0, device_id = 0;
    char tag[9] = {0};
    char before[128] = {0}, after[128] = {0};
  };
  struct Result {
    bool valid = false;
    uint32_t seq = 0;
    uint8_t poll = 0, cmd = 0, rc = 0;
    WriteField field = WriteField::TAG;
    bool sent = false;            // la trama salió al lazo
    bool answered = false;        // el equipo respondió
    bool ok = false;              // escrito (OK o aviso) y eco correcto
    bool echo_ok = false, verified = false;
    hart::RcClass cls = hart::RcClass::OK;
    char tag[9] = {0};
    char before[128] = {0}, after[128] = {0}, reread[128] = {0};
    char text[240] = {0};
  };

  WriteService(App& app, HartMaster& master, HartService& svc, DeviceCache& cache, hal::Console& con)
      : app_(app), m_(master), svc_(svc), cache_(cache), con_(con) {}

  void register_commands(Cli& cli);
  void tick(uint32_t now);

  // Paso 1. value en texto, igual que en la CLI. false: why con el porqué (guard_text() tal
  // cual si fue un candado) y guard con el código (BAD_ARGUMENT si el dato no sirve).
  bool prepare(uint8_t poll, WriteField f, const char* value, bool bypass, hart::GuardResult& guard, char* why,
               size_t n);
  // Paso 2. true: la escritura quedó en camino (el resultado llega en last()).
  bool commit(uint16_t token, hart::GuardResult& guard, char* why, size_t n);
  bool cancel();                    // false si no había nada pendiente

  State state() const { return state_; }
  bool busy() const { return state_ == State::WAIT_BUS || state_ == State::SENDING || state_ == State::REREAD; }
  const Pending& pending() const { return pend_; }
  uint32_t pending_left_ms() const;
  const Result& last() const { return res_; }

private:
  bool build_(const DeviceInfo& d, WriteField f, const char* value, hart::WriteRequest& q, char* before,
              char* after, char* why, size_t n);
  hart::GuardContext ctx_(const DeviceInfo* d, bool bypass) const;
  uint8_t reread_cmd_(WriteField f) const;
  void describe_(const DeviceInfo& d, WriteField f, char* out, size_t n) const;
  bool verify_(const DeviceInfo& d) const;
  void finish_(const char* fmt, ...) __attribute__((format(printf, 2, 3)));
  void release_();

  static void cmd_wr_(void* ctx, int argc, char** argv);
  static void cmd_confirm_(void* ctx, int argc, char** argv);
  static void cmd_cancel_(void* ctx, int argc, char** argv);

  App& app_;
  HartMaster& m_;
  HartService& svc_;
  DeviceCache& cache_;
  hal::Console& con_;
  hart::WriteSession session_;
  State state_ = State::IDLE;
  Pending pend_;
  hart::WriteRequest out_;        // lo que devolvió WriteSession::commit() (autorizado)
  Result res_;
  char fail_[80] = {0};
  bool expired_said_ = false;
  uint32_t now_ = 0, t_state_ = 0, seq_ = 0;
};

}  // namespace app

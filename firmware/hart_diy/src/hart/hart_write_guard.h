// hart_write_guard.h — Candados de escritura HART.
//
// Una escritura solo sale al lazo si pasan TODOS estos candados:
//   1. Compilado con HART_ALLOW_WRITES = 1.
//   2. Interruptor físico ESCRITURA encendido (DIP SW1 de la placa).
//   3. Equipo identificado en esta sesión (cmd 0 + cmd 15 leídos) y no protegido
//      contra escritura (cmd 15, byte 15).
//   4. En modo LAZO (lazo vivo de planta) los comandos que cambian la medición o la
//      corriente exigen que el usuario confirme "lazo en manual / bypass" (loop_ack).
//   5. Comandos de alto riesgo exigen modo experto: 6, 42 y toda escritura que no está
//      en is_known_write_command() (específicos 128..253, 254/255 y cualquier comando
//      desconocido: lo que no es lectura conocida se trata como escritura, §2.1).
//   6. El cmd 38 solo lo manda un maestro primario (regla HART).
//   7. Confirmación en 2 pasos (WriteSession): prepare() muestra qué se va a escribir
//      y devuelve un token; commit() con el mismo token, mismo equipo y en < 30 s.
#pragma once
#include "hart_write.h"

namespace hart {

enum class LoopMode : uint8_t { LAZO = 0, ALIMENTAR = 1 };  // LAZO = en paralelo a un lazo vivo

enum class WriteRisk : uint8_t {
  INFO = 1,     // TAG, mensaje, descriptor, números de serie: no mueven los 4-20 mA
  CONFIG = 2,   // rango, unidades, amortiguamiento, cero: cambian lo que ve el DCS
  FORCES_OUTPUT = 3,   // fuerzan la corriente o reinician el equipo (no se llama OUTPUT: es macro de Arduino)
};
WriteRisk write_risk(uint8_t cmd);

struct GuardContext {
  bool     compiled_in = false;     // HART_ALLOW_WRITES
  bool     switch_on = false;       // interruptor físico ESCRITURA
  bool     identified = false;      // cmd 0 + cmd 15 leídos de ESTE equipo
  uint32_t device_id = 0;
  uint8_t  hart_rev = 0;
  uint8_t  write_protect = 0;       // cmd 15 byte 15: 1 = protegido
  bool     primary_master = false;
  LoopMode loop_mode = LoopMode::LAZO;
  bool     loop_ack = false;        // "el lazo está en manual / bypass autorizado"
  bool     expert = false;
};

enum class GuardResult : uint8_t {
  OK = 0, NOT_A_WRITE, DISABLED_AT_BUILD, SWITCH_OFF, NOT_IDENTIFIED, WRITE_PROTECTED,
  NEEDS_LOOP_ACK, NEEDS_EXPERT, SECONDARY_NO_CMD38, BAD_ARGUMENT,
  NO_PENDING, TOKEN_MISMATCH, EXPIRED, DEVICE_CHANGED,
};
const char* guard_text(GuardResult r);

GuardResult check_write(const WriteRequest& req, const GuardContext& c);

class WriteSession {
public:
  static const uint32_t kTimeoutMs = 30000;
  GuardResult prepare(const WriteRequest& req, const GuardContext& c, uint32_t now_ms, uint16_t& token);
  GuardResult commit(uint16_t token, const GuardContext& c, uint32_t now_ms, WriteRequest& out);
  void cancel() { pending_ = false; }
  bool pending() const { return pending_; }
  const WriteRequest& pending_request() const { return req_; }
private:
  bool pending_ = false;
  WriteRequest req_;
  uint16_t token_ = 0;
  uint32_t t0_ = 0, dev_ = 0, seed_ = 0x9E3779B9u;
};

// Corriente fija (cmd 40): si nadie la usa en idle_ms, el firmware DEBE mandar
// cmd 40 con 0 mA para devolver el transmisor a su medición normal.
class FixedCurrentWatchdog {
public:
  explicit FixedCurrentWatchdog(uint32_t idle_ms = 300000) : idle_ms_(idle_ms) {}
  void entered(uint32_t now) { active_ = true; last_ = now; }
  void activity(uint32_t now) { last_ = now; }
  void exited() { active_ = false; }
  bool active() const { return active_; }
  bool must_exit(uint32_t now) const { return active_ && (uint32_t)(now - last_) >= idle_ms_; }
private:
  bool active_ = false;
  uint32_t last_ = 0, idle_ms_;
};

}  // namespace hart

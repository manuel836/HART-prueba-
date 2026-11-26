// hart_write_guard.cpp — ver hart_write_guard.h
#include "hart_write_guard.h"

namespace hart {

WriteRisk write_risk(uint8_t c) {
  switch (c) {
    case 17: case 18: case 19: case 22: case 49: case 59: return WriteRisk::INFO;
    case 34: case 35: case 36: case 37: case 38: case 43: case 44: case 47: return WriteRisk::CONFIG;
  }
  return WriteRisk::FORCES_OUTPUT;   // 6, 40, 41, 42, 45, 46 y cualquier específico
}

const char* guard_text(GuardResult r) {
  switch (r) {
    case GuardResult::OK:                 return "autorizado";
    case GuardResult::NOT_A_WRITE:        return "no es un comando de escritura";
    case GuardResult::DISABLED_AT_BUILD:  return "escritura deshabilitada al compilar (HART_ALLOW_WRITES = 0)";
    case GuardResult::SWITCH_OFF:         return "interruptor ESCRITURA apagado (DIP SW1)";
    case GuardResult::NOT_IDENTIFIED:     return "primero identifica el equipo (lee cmd 0 y cmd 15)";
    case GuardResult::WRITE_PROTECTED:    return "el equipo esta protegido contra escritura (puente/interruptor del transmisor)";
    case GuardResult::NEEDS_LOOP_ACK:     return "lazo vivo: confirma que el lazo esta en manual / bypass autorizado";
    case GuardResult::NEEDS_EXPERT:       return "comando de alto riesgo o desconocido: activa el modo experto";
    case GuardResult::SECONDARY_NO_CMD38: return "el cmd 38 solo lo debe mandar un maestro primario";
    case GuardResult::BAD_ARGUMENT:       return "datos invalidos para este comando";
    case GuardResult::NO_PENDING:         return "no hay escritura pendiente de confirmar";
    case GuardResult::TOKEN_MISMATCH:     return "la confirmacion no corresponde a la escritura pendiente";
    case GuardResult::EXPIRED:            return "la confirmacion expiro (30 s): vuelve a empezar";
    case GuardResult::DEVICE_CHANGED:     return "cambio el equipo conectado: vuelve a empezar";
  }
  return "?";
}

GuardResult check_write(const WriteRequest& q, const GuardContext& c) {
  if (!is_write_command(q.cmd)) return GuardResult::NOT_A_WRITE;
  if (!c.compiled_in) return GuardResult::DISABLED_AT_BUILD;
  if (!c.switch_on) return GuardResult::SWITCH_OFF;
  if (!c.identified) return GuardResult::NOT_IDENTIFIED;
  if (c.write_protect == 1) return GuardResult::WRITE_PROTECTED;
  if (q.cmd == CMD_RESET_CONFIG_FLAG && !c.primary_master) return GuardResult::SECONDARY_NO_CMD38;
  // Alto riesgo: 6, 42 y toda escritura que no sabemos armar (específicos 128..253,
  // reservados y cualquier comando desconocido de 0..127)
  if ((q.cmd == CMD_WRITE_POLLING_ADDRESS || q.cmd == CMD_DEVICE_RESET || !is_known_write_command(q.cmd)) &&
      !c.expert)
    return GuardResult::NEEDS_EXPERT;
  int el = expected_request_len(q.cmd, c.hart_rev);
  if (el >= 0 && q.len != el) return GuardResult::BAD_ARGUMENT;
  if (c.loop_mode == LoopMode::LAZO && write_risk(q.cmd) >= WriteRisk::CONFIG && !c.loop_ack)
    return GuardResult::NEEDS_LOOP_ACK;
  return GuardResult::OK;
}

GuardResult WriteSession::prepare(const WriteRequest& q, const GuardContext& c, uint32_t now, uint16_t& token) {
  GuardResult g = check_write(q, c);
  if (g != GuardResult::OK) { pending_ = false; return g; }
  // Token no adivinable "a dedazo": mezcla tiempo, equipo y comando (no es criptografía,
  // solo evita que un clic viejo o duplicado confirme otra escritura).
  seed_ = seed_ * 1664525u + 1013904223u + now * 2654435761u + c.device_id + q.cmd;
  token_ = (uint16_t)((seed_ >> 16) ^ (seed_ & 0xFFFF));
  if (token_ == 0) token_ = 1;
  req_ = q; t0_ = now; dev_ = c.device_id; pending_ = true;
  token = token_;
  return GuardResult::OK;
}

GuardResult WriteSession::commit(uint16_t token, const GuardContext& c, uint32_t now, WriteRequest& out) {
  if (!pending_) return GuardResult::NO_PENDING;
  if (token != token_) return GuardResult::TOKEN_MISMATCH;
  if ((uint32_t)(now - t0_) > kTimeoutMs) { pending_ = false; return GuardResult::EXPIRED; }
  if (c.device_id != dev_) { pending_ = false; return GuardResult::DEVICE_CHANGED; }
  GuardResult g = check_write(req_, c);        // el contexto pudo cambiar (interruptor, etc.)
  pending_ = false;
  if (g != GuardResult::OK) return g;
  out = req_;
  return GuardResult::OK;
}

}  // namespace hart

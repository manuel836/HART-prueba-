// hart_master.cpp — ver hart_master.h
#include "hart_master.h"
#include <string.h>

namespace app {

const char* master_result_text(HartMaster::Result r) {
  switch (r) {
    case HartMaster::Result::NONE: return "sin resultado";
    case HartMaster::Result::OK: return "ok";
    case HartMaster::Result::NO_RESPONSE: return "sin respuesta";
    case HartMaster::Result::BAD_FRAME: return "respuesta con errores (checksum/paridad)";
    case HartMaster::Result::COMM_ERROR: return "el equipo recibio mal nuestra trama (error de comunicacion)";
    case HartMaster::Result::DEVICE_BUSY: return "el equipo esta ocupado";
    case HartMaster::Result::CANCELLED: return "cancelada";
  }
  return "?";
}

bool HartMaster::request(const hart::Address& a, uint8_t cmd, const uint8_t* data, uint8_t n, bool once_on_silence) {
  if (reserved_ || !hart::is_read_command(cmd)) { stats_.refused++; return false; }
  return start_(a, cmd, data, n, once_on_silence);
}

bool HartMaster::request_write_(const hart::Address& a, const hart::WriteRequest& q) {
  if (!reserved_ || !hart::is_write_command(q.cmd)) { stats_.refused++; return false; }
  if (!start_(a, q.cmd, q.data, q.len, false)) return false;
  stats_.writes++;
  return true;
}

bool HartMaster::request_reserved_read_(const hart::Address& a, uint8_t cmd) {
  if (!reserved_ || !hart::is_read_command(cmd)) { stats_.refused++; return false; }
  return start_(a, cmd, nullptr, 0, false);
}

bool HartMaster::start_(const hart::Address& a, uint8_t cmd, const uint8_t* data, uint8_t n, bool once_on_silence) {
  if (busy() || listen_only_ || n > sizeof data_ || (n && !data)) {
    stats_.refused++;
    return false;
  }
  addr_ = a;
  if (cfg_.primary) addr_.b[0] |= 0x80; else addr_.b[0] &= 0x7F;
  addr_.b[0] &= (uint8_t)~0x40;            // el bit de burst solo lo pone el equipo
  cmd_ = cmd;
  n_ = n;
  if (n) memcpy(data_, data, n);
  attempt_ = 0;
  echo_only_ = false;
  once_on_silence_ = once_on_silence;
  result_ = Result::NONE;
  resp_ = hart::Frame();
  st_ = St::WAIT_BUS;
  stats_.requests++;
  return true;
}

bool HartMaster::echo_test() {
  // Difusión (dirección larga 0) + cmd 11 "leer identificación por TAG" con un TAG que no
  // existe: ningún equipo responde, y solo nos queda nuestro propio eco.
  uint8_t tag[6];
  hart::pack_ascii("#SELFTST", tag, sizeof tag);
  if (!request(hart::Address::broadcast(cfg_.primary), 11, tag, sizeof tag)) return false;
  echo_only_ = true;
  bad_echo_ = false;
  return true;
}

bool HartMaster::set_primary(bool primary) {
  if (busy()) return false;
  cfg_.primary = primary;
  cfg_.rt1_ms = primary ? HART_RT1_PRIMARY_MS : HART_RT1_SECONDARY_MS;
  return true;
}

void HartMaster::cancel() {
  if (st_ == St::SENDING) phy_.abort_tx();
  if (busy()) finish_(Result::CANCELLED);
}

void HartMaster::set_listen_only(bool on) {
  listen_only_ = on;
  if (on) cancel();                        // el modo escucha jamás transmite
}

uint8_t HartMaster::preambles_for(const hart::Address& a) const {
  if (!a.is_long) return cfg_.poll_preambles;
  for (const Learned& l : learned_) {
    if (l.used && l.addr[0] == (a.b[0] & 0x3F) && memcmp(l.addr + 1, a.b + 1, 4) == 0) return l.preambles;
  }
  return cfg_.poll_preambles;
}

void HartMaster::learn_(const hart::Frame& f) {
  if (cmd_ != 0) return;
  hart::Cmd0 c0;
  if (!hart::decode_cmd0(f.payload(), f.payload_len(), c0)) return;
  hart::Address la = hart::Address::from_cmd0(f.payload(), f.payload_len(), cfg_.primary);
  uint8_t pre = c0.min_preambles_m2s < 5 ? 5 : (c0.min_preambles_m2s > 20 ? 20 : c0.min_preambles_m2s);
  Learned* slot = nullptr;
  for (Learned& l : learned_) {
    if (l.used && l.addr[0] == (la.b[0] & 0x3F) && memcmp(l.addr + 1, la.b + 1, 4) == 0) { slot = &l; break; }
    if (!l.used && !slot) slot = &l;
  }
  if (!slot) slot = &learned_[0];          // caché llena: se recicla la primera
  slot->used = true;
  slot->addr[0] = (uint8_t)(la.b[0] & 0x3F);
  memcpy(slot->addr + 1, la.b + 1, 4);
  slot->preambles = pre;
}

bool HartMaster::same_device_(const hart::Address& a, const hart::Address& b) {
  if (a.is_long != b.is_long) return false;
  if ((a.b[0] & 0x3F) != (b.b[0] & 0x3F)) return false;
  return !a.is_long || memcmp(a.b + 1, b.b + 1, 4) == 0;
}

bool HartMaster::is_echo_(const hart::Frame& f) const {
  // Nuestra propia trama, oída por el ADC: misma dirección, comando y datos
  if (!f.is_request() || f.command != cmd_ || f.byte_count != n_) return false;
  if (f.addr.is_long != addr_.is_long || f.addr.b[0] != addr_.b[0]) return false;
  if (addr_.is_long && memcmp(f.addr.b + 1, addr_.b + 1, 4) != 0) return false;
  return n_ == 0 || memcmp(f.data, data_, n_) == 0;
}

bool HartMaster::matches_(const hart::Frame& f) const {
  return f.type() == hart::FrameType::ACK && f.command == cmd_ && same_device_(f.addr, addr_);
}

void HartMaster::on_frame_(const hart::Frame& f, uint32_t now) {
  stats_.frames_seen++;
  bool echo = (st_ == St::SENDING || st_ == St::WAIT_RESP) && f.ok() && is_echo_(f);
  if (echo) stats_.own_echoes++; else stats_.other_frames++;

  // Turno en el lazo: quién habló al último
  bool our_bit = ((f.addr.b[0] & 0x80) != 0) == cfg_.primary;
  if (f.type() == hart::FrameType::BACK) {
    stats_.burst_frames++;
    last_ = (f.ok() && our_bit) ? Last::BURST_OUR_TURN : Last::BURST_OTHER_TURN;
  } else if (f.type() == hart::FrameType::ACK) {
    // Una respuesta con errores no da turno: si traía nuestro bit, la tratamos como nuestra
    last_ = our_bit ? Last::RESP_TO_US : (f.ok() ? Last::RESP_TO_OTHER : Last::OTHER);
  } else {
    last_ = Last::OTHER;
  }

  if (listener_) listener_(listener_ctx_, f, echo, now);
  if (echo_only_ && (st_ == St::SENDING || st_ == St::WAIT_RESP)) {
    if (echo) { finish_(Result::OK); return; }
    if (!f.ok()) bad_echo_ = true;                 // nuestra trama llegó dañada
    return;
  }
  if (st_ != St::WAIT_RESP || echo || f.type() != hart::FrameType::ACK) return;

  if (!f.ok()) {                           // respuesta dañada con nuestro bit: reintento
    if (our_bit) attempt_failed_(Result::BAD_FRAME, now);
    return;
  }
  if (!our_bit || !matches_(f)) return;    // respuesta a otro maestro o de otro equipo
  uint8_t rc = f.response_code();
  if (rc & 0x80) { attempt_failed_(Result::COMM_ERROR, now); return; }
  if (rc == 32 || rc == 33 || rc == 34) { attempt_failed_(Result::DEVICE_BUSY, now); return; }
  resp_ = f;
  learn_(f);
  finish_(Result::OK);
}

void HartMaster::attempt_failed_(Result why, uint32_t now) {
  (void)now;
  switch (why) {
    case Result::NO_RESPONSE: stats_.no_response++; break;
    case Result::BAD_FRAME: stats_.bad_frames++; break;
    case Result::COMM_ERROR: stats_.comm_errors++; break;
    case Result::DEVICE_BUSY: stats_.busy++; break;
    default: break;
  }
  if (attempt_ > cfg_.retries || (why == Result::NO_RESPONSE && once_on_silence_)) { finish_(why); return; }
  stats_.retries++;
  st_ = St::WAIT_BUS;
}

void HartMaster::finish_(Result r) {
  result_ = r;
  st_ = St::DONE;
  if (r == Result::OK) {
    stats_.ok++;
    if (attempt_ == 1) stats_.ok_first_try++;
  }
}

bool HartMaster::can_talk_(uint32_t now) const {
  if (carrier_) return false;
  uint32_t q = (uint32_t)(now - t_quiet_);
  if (q < cfg_.idle_ms) return false;                 // escuchar antes de hablar
  if (q >= cfg_.rt1_ms) return true;                  // silencio largo: sin turno
  switch (last_) {
    case Last::RESP_TO_OTHER:
    case Last::BURST_OUR_TURN: return q <= cfg_.rt2_ms;                     // nuestro turno
    case Last::RESP_TO_US: return q >= cfg_.rt2_ms + cfg_.token_margin_ms;  // turno del otro
    default: return false;
  }
}

void HartMaster::tick(uint32_t now) {
  if (!started_) { started_ = true; t_quiet_ = now; }
  uint8_t b = 0, fl = 0;
  while (phy_.read_byte(b, fl)) {
    // Autoprueba: bytes con error de paridad/marco mientras sale nuestra trama = eco dañado
    // (el analizador los descarta, así que no llegaría a formarse una trama "con errores")
    if (fl && echo_only_ && (st_ == St::SENDING || st_ == St::WAIT_RESP)) bad_echo_ = true;
    if (parser_.push(b, fl, rx_)) on_frame_(rx_, now);
  }
  bool c = phy_.carrier();
  if (c) t_quiet_ = now;
  else if (carrier_) parser_.carrier_lost();
  carrier_ = c;

  switch (st_) {
    case St::WAIT_BUS: {
      if (!can_talk_(now)) return;
      uint8_t pre = preambles_for(addr_);
      sent_len_ = hart::build_frame(sent_, sizeof sent_, pre, hart::FrameType::STX, addr_, cmd_, data_, n_);
      if (!sent_len_) { finish_(Result::CANCELLED); return; }
      if (!phy_.send(sent_, sent_len_)) return;       // la PHY sigue ocupada: siguiente vuelta
      attempt_++;
      stats_.attempts++;
      st_ = St::SENDING;
      return;
    }
    case St::SENDING:
      if (phy_.tx_busy()) return;
      t_tx_end_ = now;
      st_ = St::WAIT_RESP;
      return;
    case St::WAIT_RESP: {
      uint32_t dt = (uint32_t)(now - t_tx_end_);
      if (echo_only_) {                             // el eco llega con el fin de la trama
        if (dt >= 50u && !carrier_) finish_(bad_echo_ ? Result::BAD_FRAME : Result::NO_RESPONSE);
        return;
      }
      // El timeout cuenta hasta que EMPIEZA la respuesta (STO): con portadora se espera a
      // que termine la trama (una respuesta larga dura más de 400 ms).
      if (dt >= cfg_.timeout_ms && (!carrier_ || dt >= cfg_.timeout_ms + 3000u))
        attempt_failed_(Result::NO_RESPONSE, now);
      return;
    }
    default:
      return;
  }
}

}  // namespace app

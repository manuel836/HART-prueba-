// hart_link.cpp — ver hart_link.h
#include "hart_link.h"
#include "hart_fsk_rx.h"   // banderas RX_*

namespace hart {

Address Address::polling(uint8_t poll_addr, bool primary) {
  Address a; a.is_long = false;
  a.b[0] = (uint8_t)((primary ? 0x80 : 0x00) | (poll_addr & 0x3F));
  return a;
}

Address Address::from_cmd0(const uint8_t* p, uint8_t len, bool primary) {
  Address a; a.is_long = true;
  if (len < 12) return a;
  // HART 5: byte1 = fabricante, byte2 = tipo de equipo.
  // HART 6/7: bytes1-2 = tipo de equipo expandido. En ambos casos:
  a.b[0] = (uint8_t)((primary ? 0x80 : 0x00) | (p[1] & 0x3F));
  a.b[1] = p[2];
  a.b[2] = p[9]; a.b[3] = p[10]; a.b[4] = p[11];   // ID único del equipo
  return a;
}

Address Address::broadcast(bool primary) {
  Address a; a.is_long = true;
  a.b[0] = primary ? 0x80 : 0x00;
  return a;
}

uint8_t checksum(const uint8_t* p, size_t n) {
  uint8_t c = 0;
  for (size_t i = 0; i < n; i++) c ^= p[i];
  return c;
}

size_t build_frame(uint8_t* out, size_t max, uint8_t n_pre, FrameType t, const Address& a,
                   uint8_t command, const uint8_t* data, uint8_t len, const uint8_t* status2) {
  size_t need = (size_t)n_pre + 1 + a.len() + 2 + (status2 ? 2 : 0) + len + 1;
  if (need > max) return 0;
  size_t i = 0;
  for (uint8_t k = 0; k < n_pre; k++) out[i++] = 0xFF;
  size_t start = i;
  out[i++] = (uint8_t)((a.is_long ? 0x80 : 0x00) | ((uint8_t)t & 0x07));
  for (uint8_t k = 0; k < a.len(); k++) out[i++] = a.b[k];
  out[i++] = command;
  out[i++] = (uint8_t)(len + (status2 ? 2 : 0));
  if (status2) { out[i++] = status2[0]; out[i++] = status2[1]; }
  for (uint8_t k = 0; k < len; k++) out[i++] = data[k];
  out[i] = checksum(out + start, i - start);
  i++;
  return i;
}

void FrameParser::reset() { st_ = PRE; npre_ = 0; idx_ = 0; xor_ = 0; }

static bool valid_delimiter(uint8_t d) {
  uint8_t ft = d & 0x07;
  if (ft != 1 && ft != 2 && ft != 6) return false;
  if (d & 0x18) return false;          // capa física distinta de FSK asíncrona
  return true;
}

bool FrameParser::push(uint8_t b, uint8_t flags, Frame& out) {
  if (flags & RX_ABORTED) { if (st_ != PRE) frames_bad++; reset(); return false; }
  if (st_ == PRE) {
    if (flags == 0 && b == 0xFF) { if (npre_ < 255) npre_++; return false; }
    if (flags == 0 && npre_ >= 2 && valid_delimiter(b)) {
      f_ = Frame();
      f_.preambles = npre_;
      f_.delimiter = b;
      f_.addr.is_long = (b & 0x80) != 0;
      f_.n_exp = (uint8_t)((b >> 5) & 0x03);
      alen_ = f_.addr.is_long ? 5 : 1;
      xor_ = b; idx_ = 0;
      st_ = ADDR;
      return false;
    }
    npre_ = 0;
    return false;
  }
  f_.char_errors |= flags;
  if (st_ != CHK) xor_ ^= b;
  switch (st_) {
    case ADDR:
      f_.addr.b[idx_++] = b;
      if (idx_ == alen_) { idx_ = 0; st_ = f_.n_exp ? EXP : CMD; }
      break;
    case EXP:
      f_.exp[idx_++] = b;
      if (idx_ == f_.n_exp) { idx_ = 0; st_ = CMD; }
      break;
    case CMD:
      f_.command = b; st_ = BC;
      break;
    case BC:
      f_.byte_count = b; idx_ = 0; st_ = b ? DATA : CHK;
      break;
    case DATA:
      f_.data[idx_++] = b;
      if (idx_ == f_.byte_count) st_ = CHK;
      break;
    case CHK:
      f_.checksum = b;
      f_.checksum_ok = (b == xor_);
      out = f_;
      if (out.ok()) frames_ok++; else frames_bad++;
      reset();
      return true;
    default: reset();
  }
  return false;
}

}  // namespace hart

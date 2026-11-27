// line_log.cpp — ver line_log.h
#include "line_log.h"
#include <string.h>

namespace app {

// Largo que cabe en max-1 bytes sin cortar una secuencia UTF-8 a la mitad
static size_t utf8_cut(const char* s, size_t n, size_t max) {
  if (n < max) return n;
  size_t k = max - 1;
  while (k > 0 && ((unsigned char)s[k] & 0xC0) == 0x80) k--;   // k apunta al inicio de un carácter
  return k;
}

void LineLog::add(uint32_t t, const char* text, uint8_t flags) {
  seq_++;
  Line& l = lines_[(seq_ - 1) % (uint32_t)cap_];
  l.seq = seq_;
  l.t = t;
  l.flags = flags;
  size_t n = utf8_cut(text, strlen(text), sizeof l.text);
  memcpy(l.text, text, n);
  l.text[n] = '\0';
}

const LineLog::Line* LineLog::get(uint32_t s) const {
  if (s == 0 || s > seq_ || s < oldest()) return nullptr;
  const Line& l = lines_[(s - 1) % (uint32_t)cap_];
  return l.seq == s ? &l : nullptr;
}

void LogConsole::write(const char* s) {
  out_.write(s);
  for (const char* p = s; *p; p++) {
    if (*p == '\n') {
      cur_[n_] = '\0';
      if (n_) log_.add(clock_.now_ms(), cur_);
      n_ = 0;
    } else if (*p != '\r' && n_ + 1 < sizeof cur_) {
      cur_[n_++] = *p;
    }
  }
}

}  // namespace app

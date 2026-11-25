// console.h — Texto de la CLI. ESP32: Serial a 115 200. Placa virtual: stdin/stdout.
#pragma once
#include <stdarg.h>
#include <stdio.h>

namespace hal {

struct Console {
  virtual ~Console() {}
  virtual void write(const char* s) = 0;
  virtual int read_char() = 0;   // -1 si no hay nada que leer (no bloquea)

  __attribute__((format(printf, 2, 3))) void printf(const char* fmt, ...) {
    char buf[384];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    write(buf);
  }
};

}  // namespace hal

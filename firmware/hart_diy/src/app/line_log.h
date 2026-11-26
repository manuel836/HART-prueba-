// line_log.h — Bitácoras de texto de tamaño fijo para la web (S3):
//
//   LineLog     anillo con las últimas CAP líneas, cada una con número de secuencia y hora.
//               La página pide "lo que haya después de la secuencia N" (/api/log, /api/sniff).
//   LogConsole  hal::Console que reenvía todo a la consola real (Serial / stdout) y además
//               guarda cada línea completa en un LineLog. Así la web muestra TAL CUAL los
//               mismos mensajes accionables que la CLI (loop_event_text(), pistas, etc.).
//
// Sin memoria dinámica: en el ESP32 cada LineLog ocupa CAP × (LEN + 12) bytes (~8 KB).
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "../hal/clock.h"
#include "../hal/console.h"

namespace app {

class LineLog {
public:
  static const int CAP = 32;
  static const int LEN = 248;
  struct Line {
    uint32_t seq;      // 1, 2, 3... (0 = vacía)
    uint32_t t;        // ms del reloj de la placa
    uint8_t  flags;    // uso libre (p. ej. 1 = eco de nuestra propia trama)
    char     text[LEN];
  };

  // Agrega una línea (se corta a LEN-1 bytes sin partir un carácter UTF-8).
  void add(uint32_t t, const char* text, uint8_t flags = 0);
  uint32_t seq() const { return seq_; }              // la última agregada (0 = ninguna)
  // La línea con ese número, o nullptr si ya se sobrescribió o no existe.
  const Line* get(uint32_t seq) const;
  // La más vieja que sigue guardada (0 si no hay ninguna).
  uint32_t oldest() const { return seq_ == 0 ? 0 : (seq_ > (uint32_t)CAP ? seq_ - CAP + 1 : 1); }
  void clear() { seq_ = 0; }

private:
  Line lines_[CAP];
  uint32_t seq_ = 0;
};

class LogConsole : public hal::Console {
public:
  LogConsole(hal::Console& out, LineLog& log, hal::Clock& clock) : out_(out), log_(log), clock_(clock) {}
  void write(const char* s) override;
  int read_char() override { return out_.read_char(); }

private:
  hal::Console& out_;
  LineLog& log_;
  hal::Clock& clock_;
  char cur_[LineLog::LEN];
  size_t n_ = 0;
};

}  // namespace app

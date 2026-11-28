// cli.h — Intérprete de comandos de texto. El MISMO en el ESP32 (Serial) y en la placa
// virtual (teclado o guion). Tabla fija de comandos, sin memoria dinámica.
#pragma once
#include <stddef.h>
#include "../hal/console.h"

namespace app {

class Cli {
public:
  typedef void (*Handler)(void* ctx, int argc, char** argv);
  static const int MAX_CMDS = 40;
  static const int MAX_ARGS = 10;
  static const int LINE_LEN = 160;

  explicit Cli(hal::Console& con) : con_(con) {}

  // Registra un comando. fn == nullptr agrega solo una línea de ayuda.
  bool add(const char* name, const char* usage, const char* help, Handler fn, void* ctx);
  void feed(char c);                  // arma la línea; la ejecuta al recibir '\n'
  void exec(const char* line);        // ejecuta una línea completa
  void print_help();
  hal::Console& console() { return con_; }

private:
  struct Cmd { const char* name; const char* usage; const char* help; Handler fn; void* ctx; };
  hal::Console& con_;
  Cmd cmds_[MAX_CMDS];
  int n_ = 0;
  char line_[LINE_LEN];
  size_t len_ = 0;
  bool overflow_ = false;
};

// Utilidades para los comandos
bool str_eq(const char* a, const char* b);           // sin distinguir mayúsculas
bool parse_float(const char* s, float& out);         // acepta "4.000" y "4,000"

}  // namespace app

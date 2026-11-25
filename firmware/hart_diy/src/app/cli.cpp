// cli.cpp — ver cli.h
#include "cli.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

namespace app {

bool str_eq(const char* a, const char* b) {
  if (!a || !b) return false;
  while (*a && *b) {
    if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
    a++; b++;
  }
  return *a == *b;
}

bool parse_float(const char* s, float& out) {
  if (!s || !*s) return false;
  char buf[24];
  size_t n = strlen(s);
  if (n >= sizeof buf) return false;
  for (size_t i = 0; i <= n; i++) buf[i] = (s[i] == ',') ? '.' : s[i];
  char* end = nullptr;
  float v = strtof(buf, &end);
  if (end == buf || *end != '\0') return false;
  out = v;
  return true;
}

bool Cli::add(const char* name, const char* usage, const char* help, Handler fn, void* ctx) {
  if (n_ >= MAX_CMDS) return false;
  cmds_[n_++] = Cmd{name, usage, help, fn, ctx};
  return true;
}

void Cli::print_help() {
  con_.write("Comandos:\n");
  for (int i = 0; i < n_; i++) con_.printf("  %-30s %s\n", cmds_[i].usage, cmds_[i].help);
}

void Cli::feed(char c) {
  if (c == '\r') return;
  if (c == '\n') {
    line_[len_] = '\0';
    if (overflow_) con_.write("linea demasiado larga: se ignoro\n");
    else exec(line_);
    len_ = 0;
    overflow_ = false;
    return;
  }
  if (c == 0x08 || c == 0x7f) { if (len_ > 0) len_--; return; }
  if (len_ + 1 < (size_t)LINE_LEN) line_[len_++] = c;
  else overflow_ = true;
}

void Cli::exec(const char* line) {
  char buf[LINE_LEN];                 // copia local: el comando puede volver a usar la CLI
  strncpy(buf, line, sizeof buf - 1);
  buf[sizeof buf - 1] = '\0';
  char* argv[MAX_ARGS];
  int argc = 0;
  char* p = buf;
  while (*p && argc < MAX_ARGS) {
    while (*p && isspace((unsigned char)*p)) p++;
    if (!*p) break;
    argv[argc++] = p;
    while (*p && !isspace((unsigned char)*p)) p++;
    if (*p) *p++ = '\0';
  }
  if (argc == 0) return;
  if (str_eq(argv[0], "help") || str_eq(argv[0], "ayuda") || str_eq(argv[0], "?")) { print_help(); return; }
  for (int i = 0; i < n_; i++) {
    if (cmds_[i].fn && str_eq(argv[0], cmds_[i].name)) { cmds_[i].fn(cmds_[i].ctx, argc, argv); return; }
  }
  con_.printf("comando desconocido: '%s' (escribe 'help')\n", argv[0]);
}

}  // namespace app

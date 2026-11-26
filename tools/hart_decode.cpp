// hart_decode.cpp — Decodifica capturas crudas del ADC (las mismas que produce el
// comando "capture" del firmware) usando EXACTAMENTE el núcleo del firmware.
//
//   hart_decode captura.txt [--fs 38400] [--cd-on 165] [--cd-off 140] [--bin]
//
// Formato texto: enteros (cuentas ADC) separados por comas/espacios/saltos;
// las líneas que empiezan con '#' se ignoran, salvo "#CAPTURE fs=<Hz>" que fija fs.
// Una línea con cualquier otro carácter (un mensaje del firmware que se coló entre las
// muestras, p. ej. "[hart] ...") también se ignora: sus números NO son muestras.
// Formato --bin: uint16 little-endian crudo.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <string>
#include "../firmware/hart_diy/src/hart/hart.h"

using namespace hart;

struct Ctx { FrameParser p; Frame f; FskRx* rx; uint32_t n_cd = 0; double fs; };

static bool only_samples(const char* s) {
  for (; *s; s++)
    if (!((*s >= '0' && *s <= '9') || *s == ',' || *s == ' ' || *s == '\t' || *s == '\r' || *s == '\n')) return false;
  return true;
}

int main(int argc, char** argv) {
  if (argc < 2) { std::fprintf(stderr, "uso: %s captura.txt [--fs Hz] [--cd-on c] [--cd-off c] [--bin]\n", argv[0]); return 2; }
  FskRx::Config cfg; bool bin = false;
  for (int i = 2; i < argc; i++) {
    if (!std::strcmp(argv[i], "--fs") && i + 1 < argc) cfg.fs_in_hz = (float)std::atof(argv[++i]);
    else if (!std::strcmp(argv[i], "--cd-on") && i + 1 < argc) cfg.cd_on = (float)std::atof(argv[++i]);
    else if (!std::strcmp(argv[i], "--cd-off") && i + 1 < argc) cfg.cd_off = (float)std::atof(argv[++i]);
    else if (!std::strcmp(argv[i], "--bin")) bin = true;
  }
  FILE* fp = std::fopen(argv[1], "rb");
  if (!fp) { std::perror(argv[1]); return 1; }
  std::vector<uint16_t> x;
  unsigned ignored_lines = 0;
  if (bin) {
    uint16_t v; while (std::fread(&v, 2, 1, fp) == 1) x.push_back(v);
  } else {
    char line[8192];
    while (std::fgets(line, sizeof line, fp)) {
      if (line[0] == '#') {
        const char* q = std::strstr(line, "fs=");
        if (q) cfg.fs_in_hz = (float)std::atof(q + 3);
        continue;
      }
      if (!only_samples(line)) { ignored_lines++; continue; }
      char* s = line;
      while (*s) {
        char* e; long v = std::strtol(s, &e, 10);
        if (e == s) { s++; continue; }
        if (v >= 0 && v <= 65535) x.push_back((uint16_t)v);
        s = e;
      }
    }
  }
  std::fclose(fp);
  if (x.empty()) { std::fprintf(stderr, "sin muestras\n"); return 1; }
  if (!bin && ignored_lines) std::printf("(se ignoraron %u lineas con texto: mensajes intercalados en la captura)\n", ignored_lines);
  double mean = 0; uint16_t mn = 65535, mx = 0;
  for (auto v : x) { mean += v; if (v < mn) mn = v; if (v > mx) mx = v; }
  mean /= x.size();
  std::printf("%zu muestras a %.1f Hz (%.3f s). ADC: media %.0f, min %u, max %u (pp %u cuentas)\n",
              x.size(), cfg.fs_in_hz, x.size() / cfg.fs_in_hz, mean, mn, mx, mx - mn);
  if (mn < 50 || mx > 4045) std::printf("AVISO: la señal toca los rieles del ADC (recorte)\n");

  FskRx rx; if (!rx.configure(cfg)) { std::fprintf(stderr, "configuracion invalida\n"); return 1; }
  Ctx ctx; ctx.rx = &rx; ctx.fs = cfg.fs_in_hz;
  static uint64_t sample_no = 0;
  rx.set_callbacks(
      [](void* c, uint8_t b, uint8_t fl) {
        Ctx* k = (Ctx*)c;
        if (k->p.push(b, fl, k->f)) {
          char txt[1024]; describe_frame(k->f, txt, sizeof txt);
          std::printf("[t=%8.3f s] %s\n", sample_no / k->fs, txt);
        }
      },
      [](void* c, bool on) {
        Ctx* k = (Ctx*)c;
        if (on) { k->n_cd++; std::printf("[t=%8.3f s] portadora ON  (amplitud %.0f cuentas pico)\n", sample_no / k->fs, k->rx->amplitude()); }
        else { k->p.carrier_lost(); std::printf("[t=%8.3f s] portadora OFF\n", sample_no / k->fs); }
      }, &ctx);
  for (auto v : x) { rx.push((float)v); sample_no++; }
  std::printf("\nbytes OK %u, bytes con error %u, bytes cortados al caer la portadora %u, tramas OK %u, tramas con error %u\n",
              rx.bytes_ok, rx.bytes_bad, rx.bytes_aborted, ctx.p.frames_ok, ctx.p.frames_bad);
  return 0;
}

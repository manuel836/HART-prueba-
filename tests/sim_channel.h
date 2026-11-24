// sim_channel.h — Modelo del canal (lazo 4-20 mA + front-end + ADC del ESP32)
// para pruebas en PC. Reproduce lo que verá el firmware real.
#pragma once
#include <vector>
#include <cmath>
#include <cstdint>
#include "../firmware/hart_diy/src/hart/hart.h"

namespace sim {

static const double FS_A = 384000.0;       // "tiempo continuo" simulado
static const double ADC_LSB = 3.3 / 4095;  // V/cuenta (atenuación 12 dB del ESP32)
static const double VREF = 1.32;           // polarización del ADC (divisor 15k/10k)

struct Rng {  // xorshift64* + Box-Muller (determinista)
  uint64_t s;
  explicit Rng(uint64_t seed) : s(seed * 2654435761ull + 88172645463325252ull) {}
  uint64_t u64() { s ^= s >> 12; s ^= s << 25; s ^= s >> 27; return s * 2685821657736338717ull; }
  double uni() { return (u64() >> 11) * (1.0 / 9007199254740992.0); }
  double gauss() { double u1 = uni() + 1e-12, u2 = uni(); return std::sqrt(-2 * std::log(u1)) * std::cos(2 * M_PI * u2); }
};

// Sección de 1er orden H(s) = (b1 s + b0)/(s + a0) por transformación bilineal
struct FirstOrder {
  double nb0, nb1, na1, x1 = 0, y1 = 0;
  FirstOrder(double b1, double b0, double a0, double fs) {
    double c = 2 * fs, d = c + a0;
    nb0 = (b1 * c + b0) / d; nb1 = (b0 - b1 * c) / d; na1 = (a0 - c) / d;
  }
  double step(double x) { double y = nb0 * x + nb1 * x1 - na1 * y1; x1 = x; y1 = y; return y; }
};

// Front-end RX: inversor pasa-banda (G=100k/33k, HPF 482 Hz, LPF 4.08 kHz) + antialias 15.9 kHz
struct AfeRx {
  FirstOrder hp{1, 0, 2 * M_PI * 482.0, FS_A};
  FirstOrder lp{0, 2 * M_PI * 4081.0, 2 * M_PI * 4081.0, FS_A};
  FirstOrder aa{0, 2 * M_PI * 15915.0, 2 * M_PI * 15915.0, FS_A};
  double G = 100e3 / 33e3;
  double step(double v) { return -G * aa.step(lp.step(hp.step(v))); }
};

// Genera la señal FSK de un esclavo (fuente de corriente * R de lazo) en voltios a FS_A.
inline std::vector<double> slave_signal(const uint8_t* bytes, size_t n, double vpp, double tone_err = 0.0) {
  hart::FskTx tx; hart::FskTx::Config c;
  c.fs_hz = (uint32_t)FS_A; c.center = 128; c.amplitude = 127;
  c.f_mark_hz = (uint16_t)std::lround(1200 * (1 + tone_err));
  c.f_space_hz = (uint16_t)std::lround(2200 * (1 + tone_err));
  c.baud = (uint16_t)std::lround(1200 * (1 + tone_err));
  tx.configure(c);
  tx.start(bytes, n);
  std::vector<double> v;
  v.reserve(tx.samples_for(n));
  while (tx.busy()) v.push_back((tx.next() - 128) / 127.0 * vpp / 2);
  return v;
}

// Señal del maestro (nuestro DAC -> Sallen-Key -> switch -> acoplo -> lazo 250 Ω).
// Ganancia DAC->lazo = 0.375 V/V (del análisis nodal, tools/afe_mna.py).
inline std::vector<double> master_signal(hart::FskTx& tx, const uint8_t* bytes, size_t n) {
  std::vector<double> v;
  tx.start(bytes, n);
  const int up = (int)(FS_A / tx.config().fs_hz);
  FirstOrder l1{0, 2 * M_PI * 4950.0, 2 * M_PI * 4950.0, FS_A}, l2{0, 2 * M_PI * 4950.0, 2 * M_PI * 4950.0, FS_A};
  while (tx.busy()) {
    double vd = (tx.next() - tx.config().center) * 3.3 / 255.0;
    for (int k = 0; k < up; k++) v.push_back(0.375 * l2.step(l1.step(vd)));
  }
  for (int k = 0; k < 200; k++) v.push_back(0.375 * l2.step(l1.step(0.0)));
  return v;
}

struct Impairments {
  double hum_vpp = 0, hum_hz = 60;
  double noise_vrms = 0;          // ruido blanco en el lazo
  double adc_noise_counts = 6;    // ruido del ADC del ESP32
  double fs_err = 0;              // error de la tasa del ADC (fracción)
  double tilt_hz = 0;             // polo extra por cable largo (0 = sin)
};

// Pasa la señal del lazo por el front-end y la muestrea como el ADC del ESP32 a ~38.4 kHz.
inline std::vector<uint16_t> to_adc(const std::vector<double>& loop, const Impairments& im, Rng& rng,
                                     double fs_adc = 38400.0) {
  AfeRx afe;
  FirstOrder tilt{0, 2 * M_PI * (im.tilt_hz > 0 ? im.tilt_hz : 1), 2 * M_PI * (im.tilt_hz > 0 ? im.tilt_hz : 1), FS_A};
  double ph = rng.uni() * 6.283;
  std::vector<double> a(loop.size());
  for (size_t i = 0; i < loop.size(); i++) {
    double v = loop[i];
    if (im.tilt_hz > 0) v = tilt.step(v);
    if (im.hum_vpp > 0) v += im.hum_vpp / 2 * std::sin(2 * M_PI * im.hum_hz * i / FS_A + ph);
    if (im.noise_vrms > 0) v += im.noise_vrms * rng.gauss();
    a[i] = afe.step(v) + VREF;
  }
  std::vector<uint16_t> out;
  double step = FS_A / (fs_adc * (1 + im.fs_err));
  for (double t = 0; t + 1 < a.size(); t += step) {
    size_t i = (size_t)t; double f = t - i;
    double v = a[i] * (1 - f) + a[i + 1] * f;
    double c = std::round(v / ADC_LSB + im.adc_noise_counts * rng.gauss());
    if (c < 0) c = 0;
    if (c > 4095) c = 4095;
    out.push_back((uint16_t)c);
  }
  return out;
}

inline void append_silence(std::vector<double>& v, double seconds) {
  v.insert(v.end(), (size_t)(seconds * FS_A), 0.0);
}

// Recolector de tramas: FskRx -> FrameParser
struct Collector {
  hart::FskRx rx; hart::FrameParser parser; std::vector<hart::Frame> frames; hart::Frame tmp;
  explicit Collector(const hart::FskRx::Config& c) {
    rx.configure(c);
    rx.set_callbacks(
        [](void* ctx, uint8_t b, uint8_t fl) {
          Collector* s = (Collector*)ctx;
          if (s->parser.push(b, fl, s->tmp)) s->frames.push_back(s->tmp);
        },
        [](void* ctx, bool on) { if (!on) ((Collector*)ctx)->parser.carrier_lost(); }, this);
  }
  void feed(const std::vector<uint16_t>& x) { rx.push(x.data(), x.size()); }
};

}  // namespace sim

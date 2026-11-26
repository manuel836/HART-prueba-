// fake_bus.h — PHY HART falsa de tiempos controlados: cada trama ocupa el lazo de t0 a
// t0 + duración y sus bytes llegan juntos al terminar; 'responder' hace de equipo.
// La usan test_master.cpp y test_api.cpp.
#pragma once
#include <cstdint>
#include <functional>
#include <vector>
#include "../firmware/hart_diy/src/hal/hart_phy.h"
#include "../firmware/hart_diy/src/hart/hart.h"

typedef std::vector<uint8_t> Bytes;

// ------------------------------------------------- PHY falsa con tiempos simples
// Cada trama ocupa el lazo de t0 a t0 + dur; sus bytes llegan juntos al terminar.
struct FakeBus : hal::HartPhy {
  struct Tx { uint32_t t0, t1; Bytes b; bool ours, delivered; };
  std::vector<Tx> air;
  std::vector<std::pair<uint32_t, Bytes>> sent;          // (instante, trama) que mandó el maestro
  std::function<Bytes(const hart::Frame&)> responder;     // el equipo: respuesta o vacío
  std::vector<std::pair<uint8_t, uint8_t>> rx;
  uint32_t now = 0, resp_delay = 20;
  bool forced_carrier = false;
  bool no_own_echo = false, corrupt_own_echo = false;   // para la autoprueba de eco
  hart::FrameParser parser;
  hart::Frame frame;

  static uint32_t dur(size_t n) { return (uint32_t)(n * 11000 / 1200) + 3; }
  void put(uint32_t t0, const Bytes& b, bool ours) { air.push_back({t0, t0 + dur(b.size()), b, ours, false}); }

  bool send(const uint8_t* f, size_t n) override {
    if (tx_busy()) return false;
    Bytes b(f, f + n);
    sent.push_back({now, b});
    put(now, b, true);
    return true;
  }
  bool tx_busy() override {
    for (auto& t : air) if (t.ours && now < t.t1) return true;
    return false;
  }
  int aborts = 0;                                        // tramas nuestras cortadas a la mitad
  void abort_tx() override { for (auto& t : air) if (t.ours && now < t.t1) { t.t1 = now; t.b.clear(); aborts++; } }
  bool read_byte(uint8_t& v, uint8_t& fl) override {
    if (rx.empty()) return false;
    v = rx.front().first; fl = rx.front().second; rx.erase(rx.begin());
    return true;
  }
  bool carrier() override {
    if (forced_carrier) return true;
    for (auto& t : air) if (now >= t.t0 && now < t.t1 + 1) return true;
    return false;
  }
  float carrier_amplitude() override { return 0; }
  float adc_rate_hz() override { return 38400; }
  bool start_capture(size_t) override { return false; }
  size_t read_capture(uint16_t*, size_t) override { return 0; }
  bool capturing() override { return false; }
  bool start_tone(uint16_t, uint32_t) override { return false; }

  void step() {
    for (size_t i = 0; i < air.size(); i++) {
      Tx& t = air[i];
      if (t.delivered || now < t.t1) continue;
      t.delivered = true;
      if (!(t.ours && no_own_echo))
        for (uint8_t b : t.b) rx.push_back({b, (uint8_t)(t.ours && corrupt_own_echo ? hart::RX_PARITY_ERR : 0)});
      if (!t.ours || !responder) continue;
      for (uint8_t b : t.b) {                              // el equipo oye nuestra petición
        if (!parser.push(b, 0, frame)) continue;
        Bytes r = responder(frame);
        if (!r.empty()) put(t.t1 + resp_delay, r, false);
      }
      parser.carrier_lost();
    }
  }
};

// fakes_hal.h — Dobles de prueba simples de src/hal/ (placa, ADS1115, reloj, ajustes, consola).
// Los usan test_app.cpp y test_api.cpp.
#pragma once
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>
#include "../firmware/hart_diy/src/hal/hal.h"

using hal::MeasChannel;
using hal::MeasStatus;

struct FakeBoard : hal::BoardIO {
  std::vector<std::string> log;
  bool relay = false, level_high = true, led = false;
  void set_relay(bool on) override { relay = on; log.push_back(on ? "relay1" : "relay0"); }
  bool write_enable_level() override { return level_high; }
  void set_led(bool on) override { led = on; }
};

// ADS1115 falso: cuentas según el relevador (lazo sin K1 / con K1) o una secuencia fija.
struct FakeAds : hal::MeasIO {
  const FakeBoard* board = nullptr;
  int16_t shunt_open = 0, term_open = 0;      // K1 abierto
  int16_t shunt_closed = 0, term_closed = 0;  // K1 cerrado
  std::vector<int16_t> seq_shunt, seq_term;   // si no están vacías, mandan
  size_t i_shunt = 0, i_term = 0;
  bool fail = false, busy_forever = false;
  MeasChannel ch = MeasChannel::SHUNT;
  int starts = 0;
  bool start(MeasChannel c) override { if (fail) return false; ch = c; starts++; return true; }
  MeasStatus fetch(int16_t& counts) override {
    if (fail) return MeasStatus::FAILED;
    if (busy_forever) return MeasStatus::BUSY;
    bool closed = board && board->relay;
    if (ch == MeasChannel::SHUNT) {
      if (!seq_shunt.empty()) counts = seq_shunt[i_shunt++ % seq_shunt.size()];
      else counts = closed ? shunt_closed : shunt_open;
    } else {
      if (!seq_term.empty()) counts = seq_term[i_term++ % seq_term.size()];
      else counts = closed ? term_closed : term_open;
    }
    return MeasStatus::READY;
  }
};

struct FakeClock : hal::Clock { uint32_t t = 0; uint32_t now_ms() override { return t; } };

struct MemKv : hal::KvStore {
  std::map<std::string, std::string> m;
  int commits = 0;
  bool get_float(const char* k, float& v) override {
    auto it = m.find(k); if (it == m.end()) return false; v = std::strtof(it->second.c_str(), nullptr); return true;
  }
  bool set_float(const char* k, float v) override { char b[32]; std::snprintf(b, sizeof b, "%.9g", (double)v); m[k] = b; return true; }
  bool get_int(const char* k, int32_t& v) override {
    auto it = m.find(k); if (it == m.end()) return false; v = std::atoi(it->second.c_str()); return true;
  }
  bool set_int(const char* k, int32_t v) override { m[k] = std::to_string(v); return true; }
  bool get_str(const char* k, char* o, size_t n) override {
    auto it = m.find(k); if (it == m.end()) return false; std::snprintf(o, n, "%s", it->second.c_str()); return true;
  }
  bool set_str(const char* k, const char* v) override { m[k] = v; return true; }
  bool erase(const char* k) override { m.erase(k); return true; }
  bool commit() override { commits++; return true; }
};

struct BufCon : hal::Console {
  std::string out;
  void write(const char* s) override { out += s; }
  int read_char() override { return -1; }
  bool has(const char* s) const { return out.find(s) != std::string::npos; }
};

// Cuentas para un valor físico (inversas de las escalas nominales de config.h)
static int16_t ma_counts(float ma) { return (int16_t)std::lround(ma / 1000.0f * 10.0f / (0.256f / 32768.0f)); }
static int16_t v_counts(float v) { return (int16_t)std::lround(-v / 48.0f / (2.048f / 32768.0f)); }   // AIN2−AIN3

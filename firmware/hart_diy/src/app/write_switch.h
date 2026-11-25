// write_switch.h — DIP ESCRITURA (SW1-1, GPIO18 con pull-up, activo en BAJO) con antirrebote.
//
// Arranca en OFF (lo seguro) y solo cambia cuando el nivel se sostiene debounce_ms.
// Es UNO de los candados de escritura: hart::GuardContext::switch_on (Fase S5).
#pragma once
#include <stdint.h>

namespace app {

class WriteSwitch {
public:
  explicit WriteSwitch(uint32_t debounce_ms = 50) : debounce_ms_(debounce_ms) {}
  // level_high: nivel crudo de GPIO18. Devuelve true si el estado estable cambió.
  bool update(bool level_high, uint32_t now);
  bool on() const { return on_; }   // DIP ESCRITURA en ON (GPIO18 en bajo, estable)

private:
  uint32_t debounce_ms_;
  bool on_ = false;          // estado estable
  bool cand_ = false;        // lectura candidata
  bool started_ = false;
  uint32_t t_cand_ = 0;
};

}  // namespace app

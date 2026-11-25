// write_switch.cpp — ver write_switch.h
#include "write_switch.h"

namespace app {

bool WriteSwitch::update(bool level_high, uint32_t now) {
  bool reading = !level_high;           // BAJO = DIP en ON
  if (!started_ || reading != cand_) {
    started_ = true;
    cand_ = reading;
    t_cand_ = now;
    return false;
  }
  if (cand_ != on_ && (uint32_t)(now - t_cand_) >= debounce_ms_) {
    on_ = cand_;
    return true;
  }
  return false;
}

}  // namespace app

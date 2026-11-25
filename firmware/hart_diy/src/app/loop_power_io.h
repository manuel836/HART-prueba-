// loop_power_io.h — hart::LoopPowerIO real: relevador K1 (hal::BoardIO) + medición (Meas).
//
// Es el ÚNICO lugar que mueve el relevador, y solo lo llama hart::LoopPower, que aplica
// los enclavamientos (lazo vivo, fuente activa, sin medición, sobrecorriente).
#pragma once
#include "../hal/board_io.h"
#include "../hart/loop_power.h"
#include "meas.h"

namespace app {

class BoardLoopPowerIO : public hart::LoopPowerIO {
public:
  BoardLoopPowerIO(hal::BoardIO& board, const Meas& meas) : board_(board), meas_(meas) {}
  void set_relay(bool on) override { relay_ = on; board_.set_relay(on); }
  bool measure(hart::LoopMeasurement& m) override { return meas_.get(m); }
  bool relay() const { return relay_; }   // lo último que se mandó a GPIO19

private:
  hal::BoardIO& board_;
  const Meas& meas_;
  bool relay_ = false;
};

}  // namespace app

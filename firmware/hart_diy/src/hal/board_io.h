// board_io.h — Interfaz de las salidas y entradas sueltas de la placa.
//
//   relevador K1  GPIO19: alto = Q3 energiza K1 (solo si el DIP ARMAR 24V está en ON).
//                 Úsalo SOLO a través de hart::LoopPower (CLAUDE.md §2.4).
//   ESCRITURA     GPIO18: entrada con pull-up; BAJO = DIP ESCRITURA en ON.
//   LED           GPIO2: LED azul de la DevKit (portadora / actividad).
#pragma once

namespace hal {

struct BoardIO {
  virtual ~BoardIO() {}
  virtual void set_relay(bool on) = 0;
  // Nivel eléctrico de GPIO18: true = ALTO = DIP ESCRITURA en OFF (sin antirrebote).
  virtual bool write_enable_level() = 0;
  virtual void set_led(bool on) = 0;
};

}  // namespace hal

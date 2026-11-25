// loop_power.cpp — ver loop_power.h
#include "loop_power.h"
#include <math.h>

namespace hart {

const char* loop_event_text(LoopEvent e) {
  switch (e) {
    case LoopEvent::NONE:                   return "";
    case LoopEvent::POWER_ON:               return "lazo alimentado por la placa";
    case LoopEvent::POWER_OFF:              return "alimentacion del lazo apagada";
    case LoopEvent::LIVE_LOOP_DETECTED:     return "hay voltaje en bornes: es un lazo energizado. Usa el modo LAZO (no se alimento)";
    case LoopEvent::NO_SUPPLY_OR_NOT_ARMED: return "no aparecio voltaje: interruptor ARMAR 24V apagado, puente BOOST quitado o sin fuente";
    case LoopEvent::OVERCURRENT:            return "sobrecorriente o corto en bornes: se apago la alimentacion";
    case LoopEvent::LOW_TERMINAL_VOLTAGE:   return "aviso: poco voltaje en bornes del transmisor";
    case LoopEvent::OPEN_CIRCUIT:           return "aviso: no circula corriente (nada conectado o circuito abierto)";
    case LoopEvent::MEAS_FAIL:              return "sin medicion de voltaje/corriente (ADS1115): por seguridad no se alimenta";
    case LoopEvent::ACTIVE_SOURCE_DETECTED: return "ya circula corriente con el rele abierto (transmisor de 4 hilos con JP2?): no se alimento";
  }
  return "?";
}

LoopEvent LoopPower::request_power(uint32_t now) {
  if (st_ != St::OFF) return LoopEvent::NONE;
  LoopMeasurement m;
  if (!io_.measure(m) || !m.ok) { m_ = m; return LoopEvent::MEAS_FAIL; }
  m_ = m;
  // Primero la corriente: con K1 abierto solo circula por el shunt si algo la empuja por JP2
  // (salida activa de 4 hilos), y esa misma corriente deja I x 250 ohm en bornes (3 V a 12 mA)
  // que también pasaría el umbral de lazo vivo. Las dos condiciones se niegan igual; el
  // orden solo decide cuál mensaje ve el usuario.
  if (fabsf(m.loop_ma) >= cfg_.live_ma) return LoopEvent::ACTIVE_SOURCE_DETECTED;
  if (fabsf(m.terminal_v) >= cfg_.live_v) return LoopEvent::LIVE_LOOP_DETECTED;
  io_.set_relay(true);
  st_ = St::STARTING; t_on_ = now; over_ = false; warned_open_ = false; warned_low_ = false;
  return LoopEvent::NONE;
}

LoopEvent LoopPower::request_parallel() {
  if (st_ == St::OFF) { io_.set_relay(false); return LoopEvent::NONE; }
  return off(LoopEvent::POWER_OFF);
}

LoopEvent LoopPower::poll(uint32_t now) {
  LoopMeasurement m;
  bool got = io_.measure(m) && m.ok;
  if (got) m_ = m; else m_.ok = false;
  if (st_ == St::OFF) return LoopEvent::NONE;
  if (!got) return off(LoopEvent::MEAS_FAIL);

  if (st_ == St::STARTING) {
    if ((uint32_t)(now - t_on_) < cfg_.settle_ms) return LoopEvent::NONE;
    if (m.terminal_v < 2.0f && m.loop_ma < cfg_.open_ma) return off(LoopEvent::NO_SUPPLY_OR_NOT_ARMED);
    st_ = St::ON;
    if (m.loop_ma < cfg_.open_ma) { warned_open_ = true; return LoopEvent::OPEN_CIRCUIT; }
    return LoopEvent::POWER_ON;
  }

  // ON
  if (m.loop_ma > cfg_.overcurrent_ma) {
    if (!over_) { over_ = true; t_over_ = now; }
    else if ((uint32_t)(now - t_over_) >= cfg_.overcurrent_ms) return off(LoopEvent::OVERCURRENT);
  } else over_ = false;

  if (m.loop_ma < cfg_.open_ma) {
    if (!warned_open_) { warned_open_ = true; return LoopEvent::OPEN_CIRCUIT; }
  } else warned_open_ = false;

  if (!over_ && m.loop_ma >= 3.6f && m.terminal_v < cfg_.min_terminal_v) {   // en corto no aplica
    if (!warned_low_) { warned_low_ = true; return LoopEvent::LOW_TERMINAL_VOLTAGE; }
  } else warned_low_ = false;
  return LoopEvent::NONE;
}

float ads_counts_to_volts(int16_t counts, float fsr_v) { return (float)counts * fsr_v / 32768.0f; }

float shunt_counts_to_ma(int16_t counts, float fsr_v, const MeasCal& c) {
  float ma = ads_counts_to_volts(counts, fsr_v) / c.shunt_ohm * 1000.0f;
  return ma * c.ma_gain + c.ma_offset;
}

float terminal_counts_to_v(int16_t counts, float fsr_v, const MeasCal& c) {
  float v = ads_counts_to_volts(counts, fsr_v) * c.divider;
  return v * c.v_gain + c.v_offset;
}

bool two_point_cal(float raw1, float ref1, float raw2, float ref2, float& gain, float& offset) {
  if (fabsf(raw2 - raw1) < 1e-6f) return false;
  gain = (ref2 - ref1) / (raw2 - raw1);
  offset = ref1 - gain * raw1;
  return gain > 0.5f && gain < 1.5f;     // más allá de ±50 % algo está mal conectado
}

}  // namespace hart

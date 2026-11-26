// canal_hart.cpp — ver canal_hart.h
#include "canal_hart.h"
#include <algorithm>
#include <cmath>

namespace sim {

// Turno entre maestros (los mismos valores que config.h, escritos aquí a propósito: el DCS
// simulado no comparte código con app::HartMaster)
static const uint64_t RT1_PRIMARIO_US = 303000, RT2_US = 74000, MARGEN_US = 10000, SILENCIO_US = 20000;
static const uint64_t TIMEOUT_US = 400000;

// ------------------------------------------------------------------- bus
void BusHart::transmitir(int quien, const uint8_t* b, size_t n) {
  Tx t{quien, std::vector<uint8_t>(b, b + n), ahora_, ahora_ + HART_LEAD_US + hart_bytes_us(n) + HART_TAIL_US, 0,
       UINT64_MAX};
  bool choco = false;
  for (Tx& o : tx_) {
    if (o.t_fin > ahora_) {                // sigue en el aire: se enciman
      o.choque = std::min(o.choque, ahora_);
      t.choque = ahora_;
      choco = true;
    }
  }
  if (choco) colisiones++;
  tramas++;
  tx_.push_back(t);
  if (al_transmitir) al_transmitir(quien, b, n);
}

bool BusHart::transmitiendo(int quien) const {
  for (const Tx& t : tx_) if (t.quien == quien && ahora_ < t.t_fin) return true;
  return false;
}

void BusHart::cortar(int quien) {
  for (Tx& t : tx_) {
    if (t.quien == quien && ahora_ < t.t_fin) {
      t.b.resize(t.entregados);
      t.t_fin = ahora_;
    }
  }
  if (al_cortar) al_cortar(quien);
}

bool BusHart::portadora() const {
  for (const Tx& t : tx_) if (ahora_ >= t.t0 + HART_DET_ON_US && ahora_ < t.t_fin + HART_DET_OFF_US) return true;
  return false;
}

void BusHart::avanzar(uint64_t ahora_us) {
  ahora_ = ahora_us;
  for (size_t i = 0; i < tx_.size(); i++) {
    while (tx_[i].entregados < tx_[i].b.size()) {
      size_t k = tx_[i].entregados;
      uint64_t fin_byte = tx_[i].t0 + HART_LEAD_US + hart_bytes_us(k + 1);
      if (fin_byte > ahora_) break;
      uint8_t v = tx_[i].b[k], fl = 0;
      if (fin_byte > tx_[i].choque) { v ^= 0xA5; fl = hart::RX_FRAMING_ERR; }
      tx_[i].entregados++;
      for (Oyente* o : oy_) o->byte(v, fl);
    }
  }
  tx_.erase(std::remove_if(tx_.begin(), tx_.end(),
                           [&](const Tx& t) { return t.entregados >= t.b.size() && ahora_ >= t.t_fin + HART_DET_OFF_US; }),
            tx_.end());
}

// ------------------------------------------------------------------- PHY
bool PhyBytes::send(const uint8_t* frame, size_t n) {
  if (bus_.transmitiendo(id_) || n == 0) return false;
  bus_.transmitir(id_, frame, n);
  tramas_tx++;
  return true;
}

bool PhyBytes::read_byte(uint8_t& value, uint8_t& flags) {
  if (rx_.empty()) return false;
  value = rx_.front().v;
  flags = rx_.front().fl;
  rx_.pop_front();
  return true;
}

// ---------------------------------------------------------------- equipo
static size_t buscar_delimitador(const std::vector<uint8_t>& t) {
  size_t i = 0;
  while (i < t.size() && t[i] == 0xFF) i++;
  return i;
}

static void recalcular_checksum(std::vector<uint8_t>& t, size_t ini) {
  uint8_t x = 0;
  for (size_t i = ini; i + 1 < t.size(); i++) x ^= t[i];
  t.back() = x;
}

void EquipoBus::byte(uint8_t v, uint8_t fl) {
  if (!alimentado) return;
  if (!parser_.push(v, fl, rx_)) return;
  if (!rx_.is_request() || !dev.addressed(rx_)) return;
  peticiones++;
  if (sin_respuesta) return;
  uint8_t buf[300];
  size_t n = dev.respond(rx_, buf, sizeof buf);
  if (!n) return;                          // petición dañada: un equipo real no contesta
  resp_.assign(buf, buf + n);
  size_t d = buscar_delimitador(resp_);
  if (burst && d + 1 < resp_.size()) {     // en burst, el equipo marca su bit en todas sus tramas
    resp_[d + 1] |= 0x40;
    recalcular_checksum(resp_, d);
  }
  if (danar > 0) { resp_.back() ^= 0x5A; danar--; }
  pendiente_ = true;
  t_resp_ = bus_.ahora() + (uint64_t)demora_ms * 1000ull;
}

void EquipoBus::transmitir_(std::vector<uint8_t>& t) { bus_.transmitir(id_, t.data(), t.size()); }

void EquipoBus::tick(uint64_t ahora) {
  bool c = bus_.portadora();
  if (c) t_quieto_ = ahora;
  else if (portadora_) parser_.carrier_lost();
  portadora_ = c;

  // PV que cambia: rampa y ruido (repetible), cada 100 ms
  if ((pv_rampa != 0 || pv_ruido != 0) && ahora >= t_pv_ + 100000) {
    double dt = t_pv_ ? (double)(ahora - t_pv_) / 1e6 : 0.0;
    t_pv_ = ahora;
    pv_base_ += pv_rampa * dt;
    rng_ ^= rng_ >> 12; rng_ ^= rng_ << 25; rng_ ^= rng_ >> 27;
    double u1 = ((rng_ * 2685821657736338717ull) >> 11) * (1.0 / 9007199254740992.0) + 1e-12;
    rng_ ^= rng_ >> 12; rng_ ^= rng_ << 25; rng_ ^= rng_ >> 27;
    double u2 = ((rng_ * 2685821657736338717ull) >> 11) * (1.0 / 9007199254740992.0);
    double g = std::sqrt(-2 * std::log(u1)) * std::cos(2 * M_PI * u2);
    if (dev.forced_ma < 0) dev.pv = (float)(pv_base_ + pv_ruido * g);
  }

  if (!alimentado) { pendiente_ = false; return; }
  if (pendiente_) {
    if (ahora >= t_resp_) { transmitir_(resp_); pendiente_ = false; respuestas++; }
    return;
  }
  // Burst: tras RT2 de silencio (nadie tomó el turno) manda la siguiente trama BACK,
  // alternando el bit de maestro para que primario y secundario tengan su turno.
  if (burst && !c && !bus_.transmitiendo(id_) && ahora - t_quieto_ >= RT2_US) {
    hart::Frame req;
    req.delimiter = 0x82;
    req.addr = dev.long_address(turno_primario_);
    req.command = burst_cmd;
    req.byte_count = 0;
    req.checksum_ok = true;
    req.char_errors = 0;
    uint8_t buf[300];
    int busy = dev.busy_next;
    dev.busy_next = 0;                     // el burst no consume los "ocupado" inyectados
    size_t n = dev.respond(req, buf, sizeof buf);
    dev.busy_next = busy;
    if (!n) return;
    std::vector<uint8_t> t(buf, buf + n);
    size_t d = buscar_delimitador(t);
    t[d] = 0x81;                           // BACK con dirección larga
    t[d + 1] |= 0x40;                      // bit de burst
    recalcular_checksum(t, d);
    transmitir_(t);
    bursts++;
    turno_primario_ = !turno_primario_;
    t_quieto_ = ahora;
  }
}

// -------------------------------------------------------------------- DCS
void MaestroDcs::byte(uint8_t v, uint8_t fl) {
  if (!parser_.push(v, fl, rx_)) return;
  const hart::Frame& f = rx_;
  bool primario = (f.addr.b[0] & 0x80) != 0;
  if (f.type() == hart::FrameType::BACK) ultima_ = (f.ok() && primario) ? Ultima::BURST_MI_TURNO : Ultima::OTRA;
  else if (f.type() == hart::FrameType::ACK) ultima_ = primario ? Ultima::RESP_A_MI : (f.ok() ? Ultima::RESP_AL_OTRO : Ultima::OTRA);
  else ultima_ = Ultima::OTRA;
  if (st_ != St::RESPUESTA || f.type() != hart::FrameType::ACK || !primario) return;
  if (!f.ok() || f.command != cmd_actual_) return;
  if (cmd_actual_ == 0) {
    larga_ = hart::Address::from_cmd0(f.payload(), f.payload_len(), true);
    identificado_ = larga_.is_long;
  }
  exito_ = true;
}

bool MaestroDcs::puede_hablar_(uint64_t ahora) const {
  if (portadora_) return false;
  uint64_t q = ahora - t_quieto_;
  if (q < SILENCIO_US) return false;
  if (q >= RT1_PRIMARIO_US) return true;
  if (ultima_ == Ultima::RESP_AL_OTRO || ultima_ == Ultima::BURST_MI_TURNO) return q <= RT2_US;
  if (ultima_ == Ultima::RESP_A_MI) return q >= RT2_US + MARGEN_US;
  return false;
}

void MaestroDcs::terminar_(bool bien, uint64_t ahora) {
  if (bien) ok++; else fallas++;
  st_ = St::ESPERA;
  t_prox_ = ahora + (uint64_t)periodo_ms * 1000ull;
}

void MaestroDcs::tick(uint64_t ahora) {
  bool c = bus_.portadora();
  if (c) t_quieto_ = ahora;
  else if (portadora_) parser_.carrier_lost();
  portadora_ = c;
  switch (st_) {
    case St::ESPERA:
      if (!activo || ahora < t_prox_) return;
      transacciones++;
      intento_ = 0;
      st_ = St::ACCESO;
      return;
    case St::ACCESO: {
      if (!puede_hablar_(ahora)) return;
      cmd_actual_ = identificado_ ? cmd : 0;
      hart::Address a = identificado_ ? larga_ : hart::Address::polling(poll, true);
      uint8_t buf[64];
      size_t n = hart::build_frame(buf, sizeof buf, identificado_ ? 5 : 10, hart::FrameType::STX, a, cmd_actual_,
                                   nullptr, 0);
      bus_.transmitir(id_, buf, n);
      intento_++;
      exito_ = false;
      st_ = St::ENVIANDO;
      return;
    }
    case St::ENVIANDO:
      if (bus_.transmitiendo(id_)) return;
      t_fin_tx_ = ahora;
      st_ = St::RESPUESTA;
      return;
    case St::RESPUESTA:
      if (exito_) { terminar_(true, ahora); return; }
      if (ahora - t_fin_tx_ >= TIMEOUT_US && !c) {
        if (intento_ <= 2) { reintentos++; st_ = St::ACCESO; }
        else terminar_(false, ahora);
      }
      return;
  }
}

}  // namespace sim

// canal_hart.h — Canal HART virtual en MODO BYTES (docs/simulacion.md §3.2).
//
// Las tramas viajan como bytes con los tiempos reales de Bell 202 a 1200 bps:
//   * 11 bits por carácter = 9.17 ms; 2 bits de entrada y 1 de salida de portadora;
//   * un receptor detecta la portadora 2.5 ms después de que empieza y la suelta 1 ms
//     después de que termina (como el detector de FskRx);
//   * todos oyen todo, incluido quien transmite (el ADC del ESP32 oye su propio eco);
//   * si dos transmisiones se enciman se cuenta un CHOQUE y los bytes encimados llegan
//     dañados (error de marco), como pasaría en el lazo real.
//
// Participantes: PhyBytes (nuestro módem, implementa hal::HartPhy), EquipoBus (transmisor
// simulado con burst y fallas inyectables) y MaestroDcs (maestro PRIMARIO que pregunta cada
// periodo; su lógica de turno está escrita aparte de la de app::HartMaster a propósito).
#pragma once
#include <cstdint>
#include <deque>
#include <functional>
#include <string>
#include <vector>
#include "../firmware/hart_diy/src/hal/hart_phy.h"
#include "../firmware/hart_diy/src/hart/hart.h"
#include "devices/sim_device.h"

namespace sim {

// Tiempos del enlace en microsegundos
static const uint64_t HART_LEAD_US = 1667;     // 2 bits de portadora antes del primer byte
static const uint64_t HART_TAIL_US = 833;      // 1 bit después del último
static const uint64_t HART_DET_ON_US = 2500;   // retardo de detección de portadora
static const uint64_t HART_DET_OFF_US = 1000;
inline uint64_t hart_bytes_us(uint64_t n) { return n * 11000000ull / 1200ull; }

class BusHart {
public:
  struct Oyente {
    virtual ~Oyente() {}
    virtual void byte(uint8_t valor, uint8_t banderas) = 0;   // solo guarda/analiza; no transmite
  };

  int unir(Oyente* o) { oy_.push_back(o); return (int)oy_.size() - 1; }
  void transmitir(int quien, const uint8_t* b, size_t n);
  bool transmitiendo(int quien) const;
  void cortar(int quien);
  bool portadora() const;                  // como la ve un receptor
  void avanzar(uint64_t ahora_us);         // entrega los bytes que ya terminaron
  uint64_t ahora() const { return ahora_; }
  void reiniciar_estadisticas() { colisiones = 0; tramas = 0; }

  uint32_t colisiones = 0, tramas = 0;
  // Avisos para el modo analógico: alguien empezó (o cortó) una transmisión
  std::function<void(int quien, const uint8_t* b, size_t n)> al_transmitir;
  std::function<void(int quien)> al_cortar;

private:
  struct Tx {
    int quien;
    std::vector<uint8_t> b;
    uint64_t t0, t_fin;
    size_t entregados;
    uint64_t choque;                       // desde cuándo hay otra transmisión encima
  };
  std::vector<Tx> tx_;
  std::vector<Oyente*> oy_;
  uint64_t ahora_ = 0;
};

// Interfaz común de las PHY de la placa virtual.
struct PhySim : hal::HartPhy {
  virtual void reiniciar() = 0;                 // reinicio del ESP32: TX_EN abajo, colas vacías
  virtual void avanzar(uint64_t hasta_us) { (void)hasta_us; }   // modo analógico: sintetiza el lazo
};

// Nuestro módem en modo bytes: implementa la misma interfaz que el ESP32.
class PhyBytes : public PhySim, public BusHart::Oyente {
public:
  explicit PhyBytes(BusHart& bus) : bus_(bus) { id_ = bus.unir(this); }
  bool send(const uint8_t* frame, size_t n) override;
  bool tx_busy() override { return bus_.transmitiendo(id_); }
  void abort_tx() override { bus_.cortar(id_); }
  bool read_byte(uint8_t& value, uint8_t& flags) override;
  bool carrier() override { return bus_.portadora(); }
  float carrier_amplitude() override { return bus_.portadora() ? 400.0f : 0.0f; }   // nominal
  float adc_rate_hz() override { return 38400.0f; }
  bool start_capture(size_t) override { return false; }        // solo en modo analógico
  size_t read_capture(uint16_t*, size_t) override { return 0; }
  bool capturing() override { return false; }
  bool start_tone(uint16_t, uint32_t) override { return false; }  // solo en modo analógico
  void byte(uint8_t v, uint8_t fl) override { rx_.push_back({v, fl}); }
  void reiniciar() override { abort_tx(); rx_.clear(); }
  uint32_t tramas_tx = 0;

private:
  struct B { uint8_t v, fl; };
  BusHart& bus_;
  int id_ = 0;
  std::deque<B> rx_;
};

// Transmisor simulado colgado del lazo.
class EquipoBus : public BusHart::Oyente {
public:
  EquipoBus(BusHart& bus, const Device& d) : dev(d), bus_(bus) { id_ = bus.unir(this); pv_base_ = d.pv; }
  void byte(uint8_t v, uint8_t fl) override;
  void tick(uint64_t ahora_us);
  void fijar_pv(float pv) { pv_base_ = pv; dev.pv = pv; dev.forced_ma = -1.0f; }

  Device dev;
  uint32_t demora_ms = 20;                 // tiempo de respuesta del equipo (STO = 256.7 ms)
  bool sin_respuesta = false;
  int danar = 0;                           // siguientes N respuestas con checksum malo
  bool burst = false;
  uint8_t burst_cmd = 3;
  double pv_rampa = 0, pv_ruido = 0;       // unidades/s y desviación estándar
  bool alimentado = true;                  // lo decide el modelo eléctrico
  uint32_t peticiones = 0, respuestas = 0, bursts = 0;

private:
  void transmitir_(std::vector<uint8_t>& t);
  BusHart& bus_;
  int id_ = 0;
  hart::FrameParser parser_;
  hart::Frame rx_;
  bool portadora_ = false;
  uint64_t t_quieto_ = 0, t_resp_ = 0, t_pv_ = 0;
  bool pendiente_ = false, turno_primario_ = false;
  std::vector<uint8_t> resp_;
  double pv_base_ = 0;
  uint64_t rng_ = 0x9E3779B97F4A7C15ull;
};

// Maestro PRIMARIO (DCS/PLC) que lee un equipo cada periodo. Reglas de turno de HART desde
// el punto de vista del primario (RT1 = 303 ms, el corto: siempre gana sin turno).
class MaestroDcs : public BusHart::Oyente {
public:
  explicit MaestroDcs(BusHart& bus) : bus_(bus) { id_ = bus.unir(this); }
  void byte(uint8_t v, uint8_t fl) override;
  void tick(uint64_t ahora_us);

  uint32_t periodo_ms = 1000;
  uint8_t cmd = 3, poll = 0;
  bool activo = true;
  uint32_t transacciones = 0, ok = 0, fallas = 0, reintentos = 0;
  int id() const { return id_; }

private:
  enum class St : uint8_t { ESPERA, ACCESO, ENVIANDO, RESPUESTA };
  enum class Ultima : uint8_t { NADA, RESP_A_MI, RESP_AL_OTRO, BURST_MI_TURNO, OTRA };
  bool puede_hablar_(uint64_t ahora) const;
  void terminar_(bool bien, uint64_t ahora);
  BusHart& bus_;
  int id_ = 0;
  hart::FrameParser parser_;
  hart::Frame rx_;
  St st_ = St::ESPERA;
  Ultima ultima_ = Ultima::NADA;
  bool portadora_ = false, identificado_ = false, exito_ = false;
  hart::Address larga_;
  uint8_t cmd_actual_ = 0, intento_ = 0;
  uint64_t t_quieto_ = 0, t_prox_ = 500000, t_fin_tx_ = 0;
};

}  // namespace sim

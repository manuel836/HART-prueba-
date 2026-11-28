// hart_master.h — Maestro HART portable (sin bloquear) sobre hal::HartPhy.
//
//   * Escuchar antes de hablar y turno entre maestros (config.h):
//       - nunca con portadora ni antes de HART_IDLE_BEFORE_TX_MS de silencio;
//       - tras una respuesta al OTRO maestro, o un burst con nuestro bit: turno dentro de RT2;
//       - tras una respuesta a NOSOTROS: esperar RT2 + margen (el otro maestro tiene su turno);
//       - sin turno: RT1 de silencio (secundario 41 caracteres; el primario 33 siempre gana).
//   * Timeout de 400 ms desde el fin de nuestra trama y 2 reintentos (respuesta ausente, con
//     errores, error de comunicación reportado por el equipo u "ocupado" 32/33/34).
//   * Preámbulos: 10 con dirección de sondeo; con dirección larga, los que pidió el equipo
//     en su cmd 0 (mínimo 5).
//   * Descarta el eco de su propia trama (el ADC también nos oye transmitir).
//   * Modo escucha: request() se niega; solo se reportan las tramas (CLAUDE.md §2.7).
//   * SOLO LECTURAS: request() rechaza cualquier comando que no sea una lectura conocida
//     (hart::is_read_command(), CLAUDE.md §2.1). Las escrituras (S5) solo las puede mandar
//     WriteService (friend), por request_write_(), DESPUÉS de hart::check_write() y de la
//     confirmación de hart::WriteSession; mientras tanto el maestro queda reservado. Las escrituras tendrán su propio camino en S5, a través de
//     hart::WriteSession.
#pragma once
#include "../../config.h"
#include "../hal/hart_phy.h"
#include "../hart/hart.h"

namespace app {

class HartMaster {
public:
  struct Config {
    bool     primary = HART_PRIMARY_MASTER != 0;
    uint8_t  retries = HART_RETRIES;
    uint32_t timeout_ms = HART_RESPONSE_TIMEOUT_MS;
    uint32_t idle_ms = HART_IDLE_BEFORE_TX_MS;
    uint32_t rt1_ms = HART_PRIMARY_MASTER ? HART_RT1_PRIMARY_MS : HART_RT1_SECONDARY_MS;
    uint32_t rt2_ms = HART_RT2_MS;
    uint32_t token_margin_ms = HART_TOKEN_MARGIN_MS;
    uint8_t  poll_preambles = HART_DEFAULT_PREAMBLES;
  };

  enum class Result : uint8_t {
    NONE = 0, OK, NO_RESPONSE, BAD_FRAME, COMM_ERROR, DEVICE_BUSY, CANCELLED,
  };

  struct Stats {
    uint32_t requests = 0, ok = 0, ok_first_try = 0, attempts = 0, retries = 0;
    uint32_t no_response = 0, bad_frames = 0, comm_errors = 0, busy = 0, refused = 0;
    uint32_t frames_seen = 0, own_echoes = 0, other_frames = 0, burst_frames = 0;
    uint32_t writes = 0;          // escrituras autorizadas que salieron (S5)
  };

  // Cada trama completa que se oye en el lazo (para el modo escucha y la bitácora).
  typedef void (*FrameFn)(void* ctx, const hart::Frame& f, bool own_echo, uint32_t now);

  explicit HartMaster(hal::HartPhy& phy) : phy_(phy) {}
  HartMaster(hal::HartPhy& phy, const Config& c) : phy_(phy), cfg_(c) {}

  // Empieza una transacción de LECTURA. false si hay una en curso, en modo escucha, o si el
  // comando no es una lectura conocida. El bit de maestro de la dirección lo pone el maestro.
  // once_on_silence (barridos, S4): si NADIE contesta se intenta una sola vez; si se oye algo
  // (trama con errores, error de comunicación, ocupado) se reintenta como siempre.
  bool request(const hart::Address& addr, uint8_t cmd, const uint8_t* data = nullptr, uint8_t n = 0,
               bool once_on_silence = false);
  // Autoprueba (selftest): manda UNA trama de difusión con el cmd 11 y un TAG que ningún
  // equipo tiene, y verifica que el propio receptor la decodifique igual (eco). Respeta el
  // turno y el modo escucha. Resultado: OK = eco correcto; BAD_FRAME = eco con errores;
  // NO_RESPONSE = no hubo eco.
  bool echo_test();
  void tick(uint32_t now);
  void cancel();                               // corta lo que esté en curso (y la TX)

  bool busy() const { return st_ != St::IDLE && st_ != St::DONE; }
  bool done() const { return st_ == St::DONE; }
  Result result() const { return result_; }
  const hart::Frame& response() const { return resp_; }
  uint8_t attempts() const { return attempt_; }
  void clear() { if (st_ == St::DONE) st_ = St::IDLE; }

  // Reservado por una escritura en curso: request() y echo_test() se niegan
  bool reserved() const { return reserved_; }

  void set_listener(FrameFn fn, void* ctx) { listener_ = fn; listener_ctx_ = ctx; }
  void set_listen_only(bool on);
  bool listen_only() const { return listen_only_; }
  bool primary() const { return cfg_.primary; }
  // Maestro primario o secundario (ajuste 'maestro'): cambia el bit 7 de la dirección y el
  // RT1. false si hay una transacción en curso (se reintenta cuando quede libre).
  bool set_primary(bool primary);
  bool carrier() const { return carrier_; }      // portadora vista en el último tick
  const Config& config() const { return cfg_; }
  const Stats& stats() const { return stats_; }
  void reset_stats() { stats_ = Stats(); }
  uint8_t preambles_for(const hart::Address& a) const;

private:
  // ---- Escrituras (S5): el ÚNICO camino, y solo para WriteService ----
  friend class WriteService;
  void reserve_(bool on) { reserved_ = on; }
  // Una escritura YA autorizada por check_write() + WriteSession. Exige la reserva.
  bool request_write_(const hart::Address& addr, const hart::WriteRequest& q);
  // La relectura después de escribir (lectura de la lista blanca), con el maestro reservado
  bool request_reserved_read_(const hart::Address& addr, uint8_t cmd);
  bool start_(const hart::Address& a, uint8_t cmd, const uint8_t* data, uint8_t n, bool once_on_silence);

  enum class St : uint8_t { IDLE, WAIT_BUS, SENDING, WAIT_RESP, DONE };
  enum class Last : uint8_t { NONE, RESP_TO_US, RESP_TO_OTHER, BURST_OUR_TURN, BURST_OTHER_TURN, OTHER };

  bool can_talk_(uint32_t now) const;
  void on_frame_(const hart::Frame& f, uint32_t now);
  bool is_echo_(const hart::Frame& f) const;
  bool matches_(const hart::Frame& f) const;
  void attempt_failed_(Result why, uint32_t now);
  void finish_(Result r);
  void learn_(const hart::Frame& f);
  static bool same_device_(const hart::Address& a, const hart::Address& b);

  hal::HartPhy& phy_;
  Config cfg_;
  Stats stats_;
  St st_ = St::IDLE;
  Result result_ = Result::NONE;
  bool listen_only_ = false;
  FrameFn listener_ = nullptr;
  void* listener_ctx_ = nullptr;

  // Petición en curso
  hart::Address addr_;
  uint8_t cmd_ = 0, data_[32] = {}, n_ = 0, attempt_ = 0;
  bool echo_only_ = false, bad_echo_ = false, once_on_silence_ = false;
  bool reserved_ = false;
  uint8_t sent_[64] = {};
  size_t sent_len_ = 0;
  hart::Frame resp_;
  uint32_t t_tx_end_ = 0;

  // Lo que se oye en el lazo
  hart::FrameParser parser_;
  hart::Frame rx_;
  bool carrier_ = false, started_ = false;
  uint32_t t_quiet_ = 0;           // último instante con portadora (o el arranque)
  Last last_ = Last::NONE;

  // Preámbulos aprendidos del cmd 0 (por dirección larga)
  struct Learned { bool used = false; uint8_t addr[5] = {}; uint8_t preambles = 5; };
  Learned learned_[HART_MAX_DEVICES];
};

const char* master_result_text(HartMaster::Result r);

}  // namespace app

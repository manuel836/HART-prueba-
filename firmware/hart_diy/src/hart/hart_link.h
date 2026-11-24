// hart_link.h — Capa de enlace HART: armado y análisis de tramas.
//
// Trama: [preámbulos 0xFF x N][delimitador][dirección 1 o 5][exp 0..3][comando]
//        [byte count][datos...][checksum = XOR desde delimitador hasta último dato]
// En respuestas (ACK/BACK) los 2 primeros bytes de datos son el estado:
//   data[0] = código de respuesta (o errores de comunicación si bit7=1)
//   data[1] = estado del dispositivo de campo
#pragma once
#include "hart_port.h"

namespace hart {

enum class FrameType : uint8_t { UNKNOWN = 0, BACK = 1, STX = 2, ACK = 6 };

struct Address {
  bool    is_long = false;
  uint8_t b[5] = {0, 0, 0, 0, 0};

  // Dirección corta (polling 0..63). primary=true -> maestro primario (bit7=1).
  static Address polling(uint8_t poll_addr, bool primary);
  // Dirección larga a partir de la respuesta del comando 0 (payload SIN los 2 bytes de estado).
  static Address from_cmd0(const uint8_t* cmd0_payload, uint8_t len, bool primary);
  // Dirección larga de broadcast (0) para comandos 11/21.
  static Address broadcast(bool primary);
  uint8_t len() const { return is_long ? 5 : 1; }
  uint8_t poll() const { return b[0] & 0x3F; }
};

struct Frame {
  uint8_t  delimiter = 0;
  Address  addr;
  uint8_t  n_exp = 0;
  uint8_t  exp[3] = {0, 0, 0};
  uint8_t  command = 0;
  uint8_t  byte_count = 0;
  uint8_t  data[255];
  uint8_t  preambles = 0;
  uint8_t  checksum = 0;
  bool     checksum_ok = false;
  uint8_t  char_errors = 0;      // OR de banderas RX_* de los bytes de la trama

  FrameType type() const { return (FrameType)(delimiter & 0x07); }
  bool is_request()  const { return type() == FrameType::STX; }
  bool is_response() const { return type() == FrameType::ACK || type() == FrameType::BACK; }
  bool ok() const { return checksum_ok && char_errors == 0; }
  bool from_primary_master() const { return (addr.b[0] & 0x80) != 0; }
  bool burst_bit() const { return (addr.b[0] & 0x40) != 0; }
  // Solo para respuestas:
  uint8_t response_code() const { return byte_count >= 1 ? data[0] : 0xFF; }
  uint8_t device_status() const { return byte_count >= 2 ? data[1] : 0; }
  bool comm_error() const { return (response_code() & 0x80) != 0; }
  const uint8_t* payload() const { return data + 2; }
  uint8_t payload_len() const { return byte_count >= 2 ? (uint8_t)(byte_count - 2) : 0; }
};

uint8_t checksum(const uint8_t* p, size_t n);

// Arma una trama completa (con preámbulos) en 'out'. Devuelve la longitud o 0 si no cabe.
// Para STX: status2 = nullptr. Para ACK/BACK (simulador de esclavo): status2 = 2 bytes.
size_t build_frame(uint8_t* out, size_t max, uint8_t n_preambles, FrameType t,
                   const Address& a, uint8_t command, const uint8_t* data, uint8_t len,
                   const uint8_t* status2 = nullptr);

// Analizador incremental: alimenta bytes demodulados (con sus banderas RX_*).
class FrameParser {
public:
  void reset();
  void carrier_lost() { reset(); }
  // Devuelve true cuando 'out' contiene una trama completa (puede ser inválida: ver out.ok()).
  bool push(uint8_t b, uint8_t flags, Frame& out);
  uint32_t frames_ok = 0, frames_bad = 0;
private:
  enum St : uint8_t { PRE, ADDR, EXP, CMD, BC, DATA, CHK } st_ = PRE;
  uint8_t npre_ = 0, idx_ = 0, alen_ = 1, xor_ = 0;
  Frame f_;
};

}  // namespace hart

// hart_write.h — Comandos HART de ESCRITURA (universales y de práctica común):
// armado de peticiones, verificación del eco y textos de los códigos de respuesta.
//
// IMPORTANTE: nada de este archivo transmite. Toda petición de escritura debe pasar
// por check_write() / WriteSession (hart_write_guard.h) antes de llegar al enlace.
#pragma once
#include "hart_port.h"

namespace hart {

enum WriteCmd : uint8_t {
  CMD_WRITE_POLLING_ADDRESS = 6,  CMD_WRITE_MESSAGE = 17,        CMD_WRITE_TAG_DESC_DATE = 18,
  CMD_WRITE_FINAL_ASSEMBLY = 19,  CMD_WRITE_LONG_TAG = 22,       CMD_WRITE_PV_DAMPING = 34,
  CMD_WRITE_PV_RANGE = 35,        CMD_SET_PV_URV = 36,           CMD_SET_PV_LRV = 37,
  CMD_RESET_CONFIG_FLAG = 38,     CMD_FIXED_CURRENT = 40,        CMD_SELF_TEST = 41,
  CMD_DEVICE_RESET = 42,          CMD_SET_PV_ZERO = 43,          CMD_WRITE_PV_UNITS = 44,
  CMD_TRIM_CURRENT_ZERO = 45,     CMD_TRIM_CURRENT_GAIN = 46,    CMD_WRITE_PV_TRANSFER_FN = 47,
  CMD_WRITE_PV_SENSOR_SERIAL = 49, CMD_WRITE_RESP_PREAMBLES = 59,
};

struct WriteRequest {
  uint8_t cmd = 0;
  uint8_t len = 0;
  uint8_t data[32] = {0};
  bool    echo_expected = true;   // la respuesta repite los datos (con posible redondeo)
};

// Texto UTF-8 (español) -> juego de ASCII empaquetado: mayúsculas y sin acentos
// (á->A, ñ->N, ü->U, ¿->?, ¡->!). Devuelve false si queda un carácter no representable
// o si pasa de max_chars. 'out' necesita max_chars + 1 bytes.
bool sanitize_packed(const char* in, char* out, size_t max_chars);
// Texto UTF-8 -> ISO Latin-1 (para el TAG largo). Devuelve el número de bytes o -1.
int  utf8_to_latin1(const char* in, uint8_t* out, size_t max_bytes);

// ----------------------------------------------------- armado de peticiones
// Todas devuelven false (y no tocan nada) si un argumento es inválido.
bool req_write_message(const char* msg32, WriteRequest& r);                        // 17
bool req_write_tag_desc_date(const char* tag8, const char* desc16, uint8_t day, uint8_t month,
                             uint16_t year, WriteRequest& r);                        // 18
bool req_write_final_assembly(uint32_t number, WriteRequest& r);                    // 19
bool req_write_long_tag(const char* tag32, WriteRequest& r);                        // 22
bool req_write_damping(float seconds, WriteRequest& r);                             // 34
bool req_write_range(uint8_t units, float urv, float lrv, WriteRequest& r);         // 35
bool req_write_pv_units(uint8_t units, WriteRequest& r);                            // 44
bool req_write_transfer_fn(uint8_t code, WriteRequest& r);                          // 47
bool req_write_sensor_serial(uint32_t serial, WriteRequest& r);                     // 49
bool req_write_resp_preambles(uint8_t n, WriteRequest& r);                          // 59
bool req_fixed_current(float ma, WriteRequest& r);       // 40: 0 = salir; si no, 3.5..23.0 mA
bool req_trim_current(bool gain, float measured_ma, WriteRequest& r);               // 45 / 46
bool req_write_polling_address(uint8_t addr, uint8_t hart_rev, bool loop_current_on,
                               WriteRequest& r);                                     // 6
bool req_reset_config_flag(uint8_t hart_rev, uint16_t counter, WriteRequest& r);    // 38
bool req_no_data(uint8_t cmd, WriteRequest& r);          // 36, 37, 41, 42, 43

// Longitud de datos esperada para la revisión HART dada (-1 = variable / desconocida)
int  expected_request_len(uint8_t cmd, uint8_t hart_rev);

// ------------------------------------------------- clasificación (CLAUDE.md §2.1)
// Lista BLANCA de lecturas conocidas (universales y de práctica común, sin efectos en el
// equipo): 0-3, 7-9, 11-16, 20, 21, 33, 48, 50, 54, 57, 60, 62, 63, 70, 74, 76, 80, 81,
// 84, 86, 94, 95, 105 y 115.
bool is_read_command(uint8_t cmd);
// TODO lo que no es una lectura conocida es escritura: las de arriba, los específicos
// del fabricante (128..253), los reservados (254, 255), el 31 (comando extendido) y
// cualquier comando que no conozcamos (p. ej. 39 grabar EEPROM, 71 bloquear el equipo,
// 109 control de burst). Es exactamente !is_read_command().
bool is_write_command(uint8_t cmd);
// Escrituras que este firmware sabe armar y verificar (las de req_*(): 6, 17-19, 22,
// 34-47, 49, 59). Las demás escrituras son "desconocidas" y piden modo experto.
bool is_known_write_command(uint8_t cmd);
const char* write_command_name(uint8_t cmd);

// ------------------------------------------------------------ respuestas
enum class RcClass : uint8_t { OK, WARNING, ERROR, COMM_ERROR, BUSY };
RcClass     classify_rc(uint8_t cmd, uint8_t rc);
const char* write_rc_text(uint8_t cmd, uint8_t rc);
// ¿La respuesta repite lo que pedimos? Los flotantes se comparan con tolerancia
// (el equipo puede redondear). Usar solo si classify_rc() == OK.
bool echo_matches(const WriteRequest& req, const uint8_t* payload, uint8_t n, float rel_tol = 1e-3f);

}  // namespace hart

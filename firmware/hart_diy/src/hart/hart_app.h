// hart_app.h — Capa de aplicación HART: decodificación de comandos universales,
// ASCII empaquetado, flotantes IEEE-754 big-endian y tablas comunes.
//
// Los decodificadores reciben el PAYLOAD de la respuesta (sin los 2 bytes de estado):
//   Frame f; ... decode_cmd1(f.payload(), f.payload_len(), out);
#pragma once
#include "hart_port.h"

namespace hart {

// ---------------------------------------------------------------- utilidades
float    be_float(const uint8_t* p);
void     put_be_float(uint8_t* p, float v);
uint16_t be_u16(const uint8_t* p);
uint32_t be_u24(const uint8_t* p);
// ASCII empaquetado (6 bits por carácter, 4 caracteres cada 3 bytes)
void   unpack_ascii(const uint8_t* in, size_t nbytes, char* out);  // out: nbytes*4/3 + 1
size_t pack_ascii(const char* s, uint8_t* out, size_t nbytes);     // rellena con espacios
void   rtrim(char* s);

// ---------------------------------------------------------- comandos de lectura
enum Cmd : uint8_t {
  CMD_READ_UNIQUE_ID = 0, CMD_READ_PV = 1, CMD_READ_CURRENT_PERCENT = 2,
  CMD_READ_DYNAMIC_VARS = 3, CMD_READ_MESSAGE = 12, CMD_READ_TAG_DESC_DATE = 13,
  CMD_READ_PV_SENSOR_INFO = 14, CMD_READ_DEVICE_INFO = 15, CMD_READ_FINAL_ASSY = 16,
  CMD_READ_LONG_TAG = 20, CMD_READ_ADDITIONAL_STATUS = 48,
};

struct Cmd0 {
  uint8_t  expansion = 0;            // siempre 254
  uint8_t  byte1 = 0, byte2 = 0;     // HART5: fabricante / tipo. HART7: tipo expandido
  uint16_t expanded_device_type = 0;
  uint8_t  min_preambles_m2s = 5;    // preámbulos que el equipo pide al maestro
  uint8_t  hart_revision = 0;        // 5, 6, 7
  uint8_t  device_revision = 0, software_revision = 0;
  uint8_t  hardware_revision = 0, physical_signaling = 0;
  uint8_t  flags = 0;
  uint32_t device_id = 0;            // 24 bits, único por fabricante+tipo
  bool     has_h6 = false;           // bytes 12..16
  uint8_t  min_preambles_s2m = 0, max_device_vars = 0, ext_status = 0;
  uint16_t config_change_counter = 0;
  bool     has_h7 = false;           // bytes 17..21
  uint16_t manufacturer_id16 = 0, private_label16 = 0;
  uint8_t  device_profile = 0;
  uint16_t manufacturer() const { return has_h7 ? manufacturer_id16 : byte1; }
  uint8_t  device_type() const { return byte2; }
};
struct Cmd1  { uint8_t units = 0; float pv = 0; };
struct Cmd2  { float current_ma = 0; float percent = 0; };
struct Cmd3  { float current_ma = 0; uint8_t n_vars = 0; uint8_t units[4] = {0,0,0,0}; float value[4] = {0,0,0,0}; };
struct Cmd12 { char message[33] = {0}; };
struct Cmd13 { char tag[9] = {0}; char descriptor[17] = {0}; uint8_t day = 0, month = 0; uint16_t year = 0; };
struct Cmd14 { uint32_t sensor_serial = 0; uint8_t units = 0; float upper_limit = 0, lower_limit = 0, min_span = 0; };
struct Cmd15 { uint8_t alarm_code = 0, transfer_fn = 0, range_units = 0; float urv = 0, lrv = 0, damping_s = 0;
               uint8_t write_protect = 0, private_label = 0; bool has_analog_flags = false; uint8_t analog_flags = 0; };
struct Cmd20 { char long_tag[33] = {0}; };

bool decode_cmd0 (const uint8_t* p, uint8_t n, Cmd0& o);
bool decode_cmd1 (const uint8_t* p, uint8_t n, Cmd1& o);
bool decode_cmd2 (const uint8_t* p, uint8_t n, Cmd2& o);
bool decode_cmd3 (const uint8_t* p, uint8_t n, Cmd3& o);
bool decode_cmd12(const uint8_t* p, uint8_t n, Cmd12& o);
bool decode_cmd13(const uint8_t* p, uint8_t n, Cmd13& o);
bool decode_cmd14(const uint8_t* p, uint8_t n, Cmd14& o);
bool decode_cmd15(const uint8_t* p, uint8_t n, Cmd15& o);
bool decode_cmd20(const uint8_t* p, uint8_t n, Cmd20& o);

// ------------------------------------------------------------------- tablas
// Devuelven nullptr si el código no está en la tabla (mostrar el número).
const char* unit_text(uint8_t code);
const char* manufacturer_text(uint16_t id);
const char* transfer_function_text(uint8_t code);
const char* alarm_selection_text(uint8_t code);
const char* write_protect_text(uint8_t code);
// Siempre devuelven texto:
const char* response_code_text(uint8_t rc);
// Texto de los bits de error de comunicación (cuando response_code bit7 = 1)
void comm_error_text(uint8_t rc, char* out, size_t max);
// Texto de los bits de estado del dispositivo (2º byte de estado)
void device_status_text(uint8_t st, char* out, size_t max);

}  // namespace hart

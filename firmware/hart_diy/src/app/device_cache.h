// device_cache.h — Lo leído de cada equipo (por dirección de sondeo) para la CLI, la web
// y la exportación a inventario (S3). Tamaño fijo: HART_MAX_DEVICES equipos.
#pragma once
#include "../../config.h"
#include "../hart/hart.h"

namespace app {

struct DeviceInfo {
  bool     present = false;
  uint8_t  poll = 0;
  hart::Address long_addr;
  hart::Cmd0  c0;
  bool has12 = false, has13 = false, has14 = false, has15 = false, has20 = false, has3 = false, has2 = false;
  bool has1 = false, has16 = false;
  uint32_t final_assembly = 0;             // cmd 16 (24 bits)
  bool info_done = false;                  // ya se leyó todo lo de 'info' (para exportar)
  hart::Cmd1  c1;
  hart::Cmd12 c12;
  hart::Cmd13 c13;
  hart::Cmd14 c14;
  hart::Cmd15 c15;
  hart::Cmd20 c20;
  hart::Cmd3  c3;
  hart::Cmd2  c2;
  uint8_t  st48[25] = {};
  uint8_t  st48_len = 0;
  bool     has48 = false;
  uint8_t  last_status = 0;                // byte de estado del equipo de la última respuesta
  uint32_t t_seen = 0;
  uint32_t t1 = 0, t2 = 0, t3 = 0;         // cuándo llegó el último cmd 1, 2 y 3 (ms)

  // La PV más reciente, venga del cmd 1 o del cmd 3
  bool pv(float& value, uint8_t& units, uint32_t& t) const {
    bool a = has1, b = has3 && c3.n_vars >= 1;
    if (!a && !b) return false;
    bool use1 = a && (!b || (int32_t)(t1 - t3) >= 0);
    value = use1 ? c1.pv : c3.value[0];
    units = use1 ? c1.units : c3.units[0];
    t = use1 ? t1 : t3;
    return true;
  }
};

// El TAG largo (cmd 20/22) viene en ISO Latin-1: para mostrarlo en la consola o en la web
// se pasa a UTF-8 (á = E1 -> C3 A1). out necesita hasta 2 bytes por carácter + 1.
void latin1_to_utf8(const char* in, char* out, size_t n);

class DeviceCache {
public:
  DeviceInfo* get(uint8_t poll);           // nullptr si no se conoce
  const DeviceInfo* get(uint8_t poll) const;
  DeviceInfo& upsert(uint8_t poll);        // la crea si no existe (recicla la más vieja si está llena)
  void forget(uint8_t poll);
  void clear();
  int count() const;
  const DeviceInfo* first() const;         // la de menor dirección
  const DeviceInfo& at(int i) const { return dev_[i]; }
  static const int CAPACITY = HART_MAX_DEVICES;

private:
  DeviceInfo dev_[CAPACITY];
};

}  // namespace app

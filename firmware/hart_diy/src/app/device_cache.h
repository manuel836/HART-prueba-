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
};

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

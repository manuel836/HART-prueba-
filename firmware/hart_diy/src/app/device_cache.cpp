// device_cache.cpp — ver device_cache.h
#include "device_cache.h"

namespace app {

DeviceInfo* DeviceCache::get(uint8_t poll) {
  for (DeviceInfo& d : dev_) if (d.present && d.poll == poll) return &d;
  return nullptr;
}

const DeviceInfo* DeviceCache::get(uint8_t poll) const {
  for (const DeviceInfo& d : dev_) if (d.present && d.poll == poll) return &d;
  return nullptr;
}

DeviceInfo& DeviceCache::upsert(uint8_t poll) {
  if (DeviceInfo* d = get(poll)) return *d;
  DeviceInfo* slot = nullptr;
  for (DeviceInfo& d : dev_) if (!d.present) { slot = &d; break; }
  if (!slot) {                             // llena: se recicla la que se vio hace más tiempo
    slot = &dev_[0];
    for (DeviceInfo& d : dev_) if ((int32_t)(d.t_seen - slot->t_seen) < 0) slot = &d;
  }
  *slot = DeviceInfo();
  slot->present = true;
  slot->poll = poll;
  return *slot;
}

void DeviceCache::forget(uint8_t poll) {
  if (DeviceInfo* d = get(poll)) *d = DeviceInfo();
}

void DeviceCache::clear() {
  for (DeviceInfo& d : dev_) d = DeviceInfo();
}

int DeviceCache::count() const {
  int n = 0;
  for (const DeviceInfo& d : dev_) if (d.present) n++;
  return n;
}

const DeviceInfo* DeviceCache::first() const {
  const DeviceInfo* best = nullptr;
  for (const DeviceInfo& d : dev_)
    if (d.present && (!best || d.poll < best->poll)) best = &d;
  return best;
}

}  // namespace app

// settings.cpp — ver settings.h
#include "settings.h"
#include <math.h>

namespace app {

static bool sane_gain(float g) { return g > 0.5f && g < 1.5f; }   // mismo criterio que two_point_cal

bool load_meas_cal(hal::KvStore& kv, hart::MeasCal& c) {
  float mg = 1.0f, mo = 0.0f, vg = 1.0f, vo = 0.0f;
  bool have = kv.get_float(APP_KEY_CAL_MA_GAIN, mg) && kv.get_float(APP_KEY_CAL_MA_OFFSET, mo) &&
              kv.get_float(APP_KEY_CAL_V_GAIN, vg) && kv.get_float(APP_KEY_CAL_V_OFFSET, vo);
  if (!have || !sane_gain(mg) || !sane_gain(vg) || !isfinite(mo) || !isfinite(vo) ||
      fabsf(mo) > 5.0f || fabsf(vo) > 10.0f) {
    c.ma_gain = 1.0f; c.ma_offset = 0.0f; c.v_gain = 1.0f; c.v_offset = 0.0f;
    return false;
  }
  c.ma_gain = mg; c.ma_offset = mo; c.v_gain = vg; c.v_offset = vo;
  return true;
}

bool save_meas_cal(hal::KvStore& kv, const hart::MeasCal& c) {
  bool ok = kv.set_float(APP_KEY_CAL_MA_GAIN, c.ma_gain) && kv.set_float(APP_KEY_CAL_MA_OFFSET, c.ma_offset) &&
            kv.set_float(APP_KEY_CAL_V_GAIN, c.v_gain) && kv.set_float(APP_KEY_CAL_V_OFFSET, c.v_offset);
  return kv.commit() && ok;
}

}  // namespace app

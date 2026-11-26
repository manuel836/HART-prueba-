// modelo_placa.cpp — ver modelo_placa.h
#include "modelo_placa.h"
#include <algorithm>
#include <cmath>

namespace sim {

// Tabla de SPICE con el elevador (hardware/sim/resultados.txt, TIP31C típico): voltaje en
// bornes del transmisor contra la corriente del lazo. El punto de 0 mA se extrapola con la
// pendiente entre 3.6 y 4 mA (sin transmisor el voltaje en vacío queda en ≈ 22.7 V).
static const double TABLA_I[] = {0.0, 3.6, 4.0, 12.0, 20.0, 21.0, 22.5};
static const double TABLA_V[] = {22.71, 21.45, 21.31, 18.58, 15.92, 15.59, 15.09};
static const int TABLA_N = 7;
static const double VSUP_TABLA = 23.7;   // TP6 con el elevador (24 V menos D7)
static const double VSUP_MIN = 3.0;      // abajo de esto no hay etapa de 24 V
static const double R22_KOHM = 0.240;

double v_etapa(double i, double vsup) {
  double v;
  if (i <= TABLA_I[0]) {
    v = TABLA_V[0];
  } else if (i >= TABLA_I[TABLA_N - 1]) {
    double m = (TABLA_V[TABLA_N - 1] - TABLA_V[TABLA_N - 2]) / (TABLA_I[TABLA_N - 1] - TABLA_I[TABLA_N - 2]);
    v = TABLA_V[TABLA_N - 1] + (i - TABLA_I[TABLA_N - 1]) * m;
  } else {
    int k = 0;
    while (k < TABLA_N - 2 && i > TABLA_I[k + 1]) k++;
    double f = (i - TABLA_I[k]) / (TABLA_I[k + 1] - TABLA_I[k]);
    v = TABLA_V[k] + f * (TABLA_V[k + 1] - TABLA_V[k]);
  }
  v += vsup - VSUP_TABLA;
  return v > 0 ? v : 0;
}

double i_limite(double vsup) {
  if (vsup < VSUP_MIN) return 0;
  return 30.7 + (vsup - VSUP_TABLA) * (0.4 / 5.6);   // 30.7 mA con 23.7 V, 31.1 mA con 29.3 V
}

// Corriente que entrega la etapa si en bornes hay v (inversa de v_etapa; D5 no deja regresar).
static double i_etapa(double v, double vsup) {
  if (vsup < VSUP_MIN || v_etapa(0, vsup) <= v) return 0;
  double ilim = i_limite(vsup);
  if (v_etapa(ilim, vsup) >= v) return ilim;
  double lo = 0, hi = ilim;
  for (int k = 0; k < 60; k++) {
    double mid = 0.5 * (lo + hi);
    if (v_etapa(mid, vsup) > v) lo = mid; else hi = mid;
  }
  return 0.5 * (lo + hi);
}

const char* nombre_carga(Carga c) {
  switch (c) {
    case Carga::NADA: return "nada";
    case Carga::TX2: return "tx2";
    case Carga::TX4: return "tx4";
    case Carga::LAZO_VIVO: return "lazo_vivo";
    case Carga::RESISTENCIA: return "resistencia";
  }
  return "?";
}

const char* nombre_falla(Falla f) {
  switch (f) {
    case Falla::NINGUNA: return "ninguna";
    case Falla::CORTO: return "corto";
    case Falla::ABIERTO: return "abierto";
    case Falla::EXTERNO: return "externo";
    case Falla::ADS: return "ads";
    case Falla::ALREVES: return "alreves";
  }
  return "?";
}

Nodos resolver(const EstadoPlaca& e) {
  Nodos n;
  double boost = (e.jp1 && e.usb) ? VSUP_TABLA : 0.0;
  double ext = e.fuente_ext_v > 0.7 ? e.fuente_ext_v - 0.7 : 0.0;
  n.vsup = std::max(boost, ext);
  n.k1 = e.gpio19 && e.dip_armar && e.usb;
  const bool etapa = n.vsup >= VSUP_MIN;
  const double r_sh = e.err.shunt_ohm / 1000.0;   // kΩ: V = mA · kΩ

  // Lo que hay en bornes (las fallas mandan sobre la carga del escenario)
  enum class Q { NADA, TX2, TX4, VIVO, FUENTE, CORTO, DIODO, RES } q;
  switch (e.falla) {
    case Falla::CORTO: q = Q::CORTO; break;
    case Falla::ABIERTO: q = Q::NADA; break;
    case Falla::EXTERNO: q = Q::FUENTE; break;
    case Falla::ALREVES: q = Q::DIODO; break;
    default:
      switch (e.carga) {
        case Carga::TX2: q = Q::TX2; break;
        case Carga::TX4: q = Q::TX4; break;
        case Carga::LAZO_VIVO: q = Q::VIVO; break;
        case Carga::RESISTENCIA: q = Q::RES; break;
        default: q = Q::NADA; break;
      }
  }

  if (n.k1) {
    // ALIMENTAR: etapa -> K1 -> R22 -> LAZO+ ... LAZO− -> K1 -> shunt -> GND
    double ilim = etapa ? i_limite(n.vsup) : 0.0;
    double i = 0, v = 0;
    switch (q) {
      case Q::NADA:
        v = etapa ? v_etapa(0, n.vsup) : 0;
        break;
      case Q::TX2: {
        if (!etapa) break;
        double want = std::min(e.tx_ma, ilim);
        if (v_etapa(want, n.vsup) >= e.tx_vmin) {
          i = want;
        } else if (v_etapa(0, n.vsup) >= e.tx_vmin) {   // no le alcanza: se queda en su voltaje mínimo
          double lo = 0, hi = want;
          for (int k = 0; k < 60; k++) {
            double mid = 0.5 * (lo + hi);
            if (v_etapa(mid, n.vsup) >= e.tx_vmin) lo = mid; else hi = mid;
          }
          i = lo;
        }
        v = v_etapa(i, n.vsup);
        n.i_carga_ma = i;
        break;
      }
      case Q::CORTO:
        i = ilim; v = 0; n.i_carga_ma = i;
        break;
      case Q::DIODO:   // transmisor al revés: conduce su diodo de protección
        i = ilim; v = etapa ? 0.7 : 0; n.i_carga_ma = i;
        break;
      case Q::RES: {   // resistor solo: la etapa lo alimenta (con 250 ohm pide más de 31 mA: limita)
        if (!etapa) break;
        double r_k = e.r_ohm / 1000.0;
        if (v_etapa(ilim, n.vsup) >= ilim * r_k) { i = ilim; }
        else {
          double lo = 0, hi = ilim;
          for (int k = 0; k < 60; k++) {
            double mid = 0.5 * (lo + hi);
            if (v_etapa(mid, n.vsup) > mid * r_k) lo = mid; else hi = mid;
          }
          i = lo;
        }
        v = i * r_k;
        n.i_carga_ma = i;
        break;
      }
      case Q::FUENTE:  // voltaje externo rígido en bornes
        v = e.falla_v;
        i = etapa ? i_etapa(v, n.vsup) : 0;
        n.i_carga_ma = i;
        break;
      case Q::VIVO: {  // la etapa y la fuente del DCS alimentan juntas al transmisor
        double lo = 0, hi = 40;
        for (int k = 0; k < 80; k++) {
          double mid = 0.5 * (lo + hi);
          double g = i_etapa(mid, n.vsup) + (e.dcs_v - mid) / e.dcs_ohm * 1000.0 - e.tx_ma;
          if (g > 0) lo = mid; else hi = mid;
        }
        v = 0.5 * (lo + hi);
        i = i_etapa(v, n.vsup);
        n.i_carga_ma = e.tx_ma;
        break;
      }
      case Q::TX4:
        if (e.jp2) {   // JP2 + K1: el limitador queda en corto contra el shunt, más la salida activa
          n.i_shunt_ma = ilim + e.tx_ma;
          n.v_ln = n.i_shunt_ma * r_sh;
          n.v_lp = n.v_ln + e.tx_ma * R22_KOHM;
          n.i_carga_ma = e.tx_ma;
        } else {       // nada regresa por el shunt; la salida activa se va a su voltaje máximo
          n.v_lp = std::max(etapa ? v_etapa(0, n.vsup) : 0.0, e.tx4_vmax);
        }
        return n;
    }
    n.i_shunt_ma = i;
    n.v_ln = i * r_sh;
    n.v_lp = n.v_ln + v;
    return n;
  }

  // K1 en reposo (LAZO o 4 HILOS): no hay camino de DC hacia la etapa de 24 V.
  double v = 0;
  switch (q) {
    case Q::VIVO:
      v = e.dcs_v - e.tx_ma * e.dcs_ohm / 1000.0;
      n.i_carga_ma = e.tx_ma;
      break;
    case Q::FUENTE:
      v = e.falla_v;
      break;
    case Q::TX4:   // mA− a COM: LAZO− queda en tierra por su divisor
      if (e.jp2) {
        double i = std::min(e.tx_ma, e.tx4_vmax / (R22_KOHM + r_sh));
        n.i_shunt_ma = i;
        n.i_carga_ma = i;
        n.v_lp = i * (R22_KOHM + r_sh);
      } else {
        n.v_lp = e.tx4_vmax;
      }
      return n;
    default:
      break;
  }
  n.v_lp = v / 2;   // tierra de la placa flotante: los divisores la dejan a la mitad
  n.v_ln = -v / 2;
  return n;
}

// ------------------------------------------------------------- ADS1115 virtual
double AdsVirtual::ruido_() {
  int r = (int)std::lround(e_.err.ads_ruido);
  if (r <= 0) return 0;
  rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;   // xorshift32: repetible
  return (double)((int)(rng_ % (uint32_t)(2 * r + 1)) - r);
}

int16_t AdsVirtual::convertir_(hal::MeasChannel ch) {
  Nodos n = resolver(e_);
  double v, fsr, gan, off;
  if (ch == hal::MeasChannel::SHUNT) {
    v = n.i_shunt_ma / 1000.0 * e_.err.shunt_ohm;   // AIN0 − AIN1
    fsr = FSR_SHUNT; gan = e_.err.ads_gan_ma; off = e_.err.ads_off_ma;
  } else {
    v = (n.v_ln - n.v_lp) / e_.err.divisor;         // AIN2 − AIN3
    fsr = FSR_BORNES; gan = e_.err.ads_gan_v; off = e_.err.ads_off_v;
  }
  double c = std::round(v / (fsr / 32768.0) * gan + off + ruido_());
  return (int16_t)std::max(-32768.0, std::min(32767.0, c));   // el PGA satura
}

bool AdsVirtual::start(hal::MeasChannel ch) {
  if (e_.falla == Falla::ADS) { ocupado_ = false; return false; }
  resultado_ = convertir_(ch);
  t_ini_ = reloj_.now_ms();
  ocupado_ = true;
  conversiones++;
  return true;
}

hal::MeasStatus AdsVirtual::fetch(int16_t& counts) {
  if (e_.falla == Falla::ADS || !ocupado_) return hal::MeasStatus::FAILED;
  if ((uint32_t)(reloj_.now_ms() - t_ini_) < CONV_MS) return hal::MeasStatus::BUSY;
  counts = resultado_;
  ocupado_ = false;
  return hal::MeasStatus::READY;
}

}  // namespace sim

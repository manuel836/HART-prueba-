// modelo_placa.h — Modelo eléctrico en DC de la placa v2 y de lo conectado en bornes.
//
// Valores de hardware/sim/resultados.txt (ngspice) y del netlist (hardware/scripts/netlist.py):
//   * VSUP = 23.7 V con JP1 puesto y USB presente; FUENTE EXT: V − 0.7 V; gana la mayor.
//   * Etapa (multiplicador de capacitancia + limitador + R22 240 Ω + shunt 10 Ω): voltaje en
//     bornes del transmisor interpolado de la tabla de SPICE (21.31 / 18.58 / 15.92 V a
//     4 / 12 / 20 mA con el elevador), desplazado con VSUP. Límite: 30.7 mA (31.1 a 30 V).
//   * K1 (DPDT): cierra solo si GPIO19 = 1, el DIP ARMAR 24V en ON y hay 5 V.
//       polo 1: VOUT -> LPS (R22 -> LAZO+)      polo 2: LAZO− -> SHT (shunt -> GND)
//   * JP2 une LPS con SHT (4 HILOS: LAZO+ -> R22 -> shunt -> GND).
//   * Con K1 abierto la tierra de la placa flota respecto al lazo (power bank): los
//     divisores de 4.7 MΩ la dejan a la mitad, LAZO+ = +V/2 y LAZO− = −V/2.
//   * ADS1115: AIN0−AIN1 = I·R23, AIN2−AIN3 = (V(LAZO−) − V(LAZO+)) / divisor, con errores
//     de ganancia y offset, ruido y saturación del PGA (el firmware no los conoce: para eso
//     está la calibración de 2 puntos).
#pragma once
#include <cstdint>
#include "../firmware/hart_diy/src/hal/clock.h"
#include "../firmware/hart_diy/src/hal/meas_io.h"

namespace sim {

enum class Carga : uint8_t { NADA, TX2, TX4, LAZO_VIVO, RESISTENCIA };
enum class Falla : uint8_t { NINGUNA, CORTO, ABIERTO, EXTERNO, ADS, ALREVES };

struct ErroresPlaca {          // la placa "real" no es igual a los valores nominales del firmware
  double shunt_ohm = 10.06;    // R23 de 1 % (el firmware supone 10.00)
  double divisor = 48.15;      // (R26 + R27)/R27 con tolerancias (el firmware supone 48)
  double ads_gan_ma = 1.003, ads_off_ma = 4.0;   // canal del shunt: ganancia y offset (cuentas)
  double ads_gan_v = 0.998, ads_off_v = -3.0;    // canal de bornes
  double ads_ruido = 2.0;      // ruido uniforme de ± cuentas
};

struct EstadoPlaca {
  // salidas del firmware
  bool gpio19 = false;
  bool led = false;
  // interruptores y puentes
  bool usb = true, jp1 = true, jp2 = false, dip_armar = true, dip_escritura = false;
  double fuente_ext_v = 0;     // J3 (0 = sin fuente)
  // lo conectado en bornes
  Carga carga = Carga::NADA;
  double tx_ma = 12.0;         // corriente que pide el transmisor (2 hilos) o entrega (4 hilos)
  double tx_vmin = 10.5;       // voltaje mínimo de arranque del transmisor de 2 hilos
  double tx4_vmax = 20.0;      // voltaje máximo de la salida activa de 4 hilos (en vacío)
  double dcs_v = 24.0, dcs_ohm = 250.0;   // lazo vivo: fuente y resistencia del DCS
  double r_ohm = 250.0;        // carga RESISTENCIA: resistor solo entre LAZO+ y LAZO−
  Falla falla = Falla::NINGUNA;
  double falla_v = 24.0;       // voltaje de la falla "externo"
  ErroresPlaca err;
};

struct Nodos {
  bool k1 = false;             // K1 cerrado de verdad (bobina energizada)
  double vsup = 0;             // después del OR de diodos (TP6)
  double v_lp = 0, v_ln = 0;   // LAZO+ y LAZO− respecto a la tierra de la placa
  double i_shunt_ma = 0;       // por R23
  double i_carga_ma = 0;       // por lo conectado (lo que marca un multímetro en serie)
  double v_bornes() const { return v_lp - v_ln; }
};

double v_etapa(double i_ma, double vsup);   // V disponible en bornes del transmisor con i_ma
double i_limite(double vsup);               // corriente del limitador (corto)
Nodos resolver(const EstadoPlaca& e);
const char* nombre_carga(Carga c);
const char* nombre_falla(Falla f);

// ADS1115 virtual: implementa hal::MeasIO sobre el modelo.
class AdsVirtual : public hal::MeasIO {
public:
  AdsVirtual(const EstadoPlaca& e, hal::Clock& reloj) : e_(e), reloj_(reloj) {}
  bool start(hal::MeasChannel ch) override;
  hal::MeasStatus fetch(int16_t& counts) override;
  void sembrar(uint32_t semilla) { rng_ = semilla ? semilla : 1; }
  uint32_t conversiones = 0;

  static constexpr double FSR_SHUNT = 0.256, FSR_BORNES = 2.048;
  static constexpr uint32_t CONV_MS = 8;   // 128 SPS

private:
  int16_t convertir_(hal::MeasChannel ch);
  double ruido_();
  const EstadoPlaca& e_;
  hal::Clock& reloj_;
  bool ocupado_ = false;
  uint32_t t_ini_ = 0;
  int16_t resultado_ = 0;
  uint32_t rng_ = 12345;
};

}  // namespace sim

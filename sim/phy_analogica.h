// phy_analogica.h — Nuestro módem HART en MODO ANALÓGICO (docs/simulacion.md §3.2).
//
// El lazo se sintetiza a 384 kHz ("tiempo continuo") con los modelos de tests/sim_channel.h:
//   * equipos y DCS: FSK de fase continua (FskTx a 384 kHz) con la amplitud que da su
//     corriente HART sobre la impedancia del lazo del modo (resultados.txt: 290 Ω en
//     ALIMENTAR, 247 Ω en LAZO y 4 HILOS), con error de frecuencia opcional;
//   * nuestro TX: el MISMO FskTx del ESP32 a 38.4 kHz (centro y amplitud de config.h),
//     retenido entre muestras, filtrado por el Sallen-Key (2 polos a 4.95 kHz) y llevado a
//     bornes con la ganancia TXA->bornes del modo (0.443 ALIMENTAR, 0.348 LAZO, 0.411
//     4 HILOS, 0.375 sobre 250 Ω solos);
//   * todo se suma con hum y ruido, pasa por el front-end de recepción (AfeRx) y se muestrea
//     como el ADC de 12 bits del ESP32 (atenuación 12 dB, ruido y error de reloj), y lo
//     demodula el mismo FskRx del ESP32. El eco propio y la portadora salen del demodulador.
//
// Los equipos y el DCS siguen recibiendo los bytes por el bus (sus módems se suponen
// buenos); lo que se prueba aquí es NUESTRO receptor, nuestro modulador (selftest) y la
// captura cruda (cap) que analizan tools/hart_decode y tools/analyze_capture.py.
#pragma once
#include <cstdint>
#include <deque>
#include <memory>
#include <vector>
#include "../firmware/hart_diy/config.h"
#include "../tests/sim_channel.h"
#include "canal_hart.h"

namespace sim {

struct ConfigAnalogica {
  double senal_mvpp = 0;     // > 0: amplitud de los equipos en el lazo; si no, amplitud_ma × Z
  double amplitud_ma = 1.0;  // mApp de los equipos (norma HART: 1 mApp)
  double dcs_mvpp = 500;     // amplitud del maestro primario en el lazo
  double tono_err = 0;       // error de frecuencia de los equipos (fracción: -0.01 = -1 %)
  double hum_vpp = 0, hum_hz = 60;
  double ruido_vrms = 0;     // ruido blanco en el lazo
  double adc_ruido = 6;      // cuentas rms
  double fs_err = 0;         // error del reloj del ADC (fracción)
  uint64_t semilla = 1;
};

class PhyAnalogica : public PhySim, public BusHart::Oyente {
public:
  PhyAnalogica(BusHart& bus, const ConfigAnalogica& c);
  ~PhyAnalogica() override;

  // hal::HartPhy
  bool send(const uint8_t* frame, size_t n) override;
  bool tx_busy() override { return tx_.busy() || tono_rest_ > 0; }
  void abort_tx() override;
  bool read_byte(uint8_t& value, uint8_t& flags) override;
  bool carrier() override { return rx_.carrier(); }
  float carrier_amplitude() override { return rx_.amplitude(); }
  float adc_rate_hz() override { return fs_medida_; }
  bool start_capture(size_t n) override;
  size_t read_capture(uint16_t* dst, size_t max) override;
  bool capturing() override { return cap_falta_ > 0; }
  bool start_tone(uint16_t hz, uint32_t ms) override;
  bool set_modem(uint8_t dac_center, uint8_t dac_amplitude, uint16_t cd_on, uint16_t cd_off) override;

  // PhySim
  void reiniciar() override;
  void avanzar(uint64_t hasta_us) override;
  void byte(uint8_t, uint8_t) override {}   // no usa los bytes ideales: demodula el lazo

  // Lo pone la placa virtual según el modo de conexión
  void fijar_lazo(double z_rx_ohm, double tx_ganancia) { z_rx_ = z_rx_ohm; tx_gan_ = tx_ganancia; }
  void fijar_dcs(int id) { id_dcs_ = id; }
  double senal_equipos_vpp() const;
  double tx_ganancia() const { return tx_gan_; }

  ConfigAnalogica cfg;
  uint32_t bytes_rx = 0, bytes_mal = 0, bytes_cortados = 0;   // cortados: al caer la portadora

private:
  struct Gen {
    int quien;
    std::vector<uint8_t> b;
    hart::FskTx tx;
    uint64_t n0;
    double vpp;
  };
  void nuevo_gen_(int quien, const uint8_t* b, size_t n);
  void configurar_rx_();
  void aplicar_modem_();             // los ajustes pendientes, con el lazo y el TX en reposo
  double gauss_();                 // Box-Muller por pares (la mitad de log/sqrt por muestra)

  BusHart& bus_;
  int id_ = 0, id_dcs_ = -1;
  double z_rx_ = 290, tx_gan_ = 0.443;

  // Ajustes del módem (S4): se aplican en reposo (FskRx::configure reinicia el demodulador)
  uint8_t centro_ = HART_DAC_CENTER, amp_ = HART_DAC_AMPLITUDE;
  uint16_t cd_on_ = HART_CD_ON_COUNTS, cd_off_ = HART_CD_OFF_COUNTS;
  bool modem_pend_ = false;

  // Nuestro transmisor (ESP32)
  hart::FskTx tx_;
  std::vector<uint8_t> tx_buf_;
  uint32_t tono_rest_ = 0;
  double tono_fase_ = 0, tono_inc_ = 0;
  uint8_t code_ = 0;
  FirstOrder sk1_{0, 2 * M_PI * 4950.0, 2 * M_PI * 4950.0, FS_A};
  FirstOrder sk2_{0, 2 * M_PI * 4950.0, 2 * M_PI * 4950.0, FS_A};

  // Lazo y receptor
  std::vector<std::unique_ptr<Gen>> gens_;
  AfeRx afe_;
  Rng rng_;
  double hum_fase_ = 0;
  double hum_c_ = 1, hum_s_ = 0;   // fasor del hum (rota una muestra a la vez)
  double hum_w_ = -1;
  bool g_hay_ = false;
  double g_sig_ = 0;
  uint64_t n_ = 0;               // muestra a 384 kHz que sigue
  double t_adc_ = 0;             // posición (en muestras de 384 kHz) de la siguiente del ADC
  double paso_adc_ = 10.0;
  double a_prev_ = VREF;
  hart::FskRx rx_;
  std::deque<std::pair<uint8_t, uint8_t>> rxq_;

  // Tasa del ADC medida (muestras por segundo virtual) y captura
  float fs_medida_ = 38400.0f;
  uint64_t cuenta_seg_ = 0, n_seg_ = 0;
  std::deque<uint16_t> cap_;
  size_t cap_falta_ = 0;
};

}  // namespace sim

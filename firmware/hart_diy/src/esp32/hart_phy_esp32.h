// hart_phy_esp32.h — La capa física HART del ESP32 (S6): hal::HartPhy con el módem por
// software del núcleo (hart::FskRx / hart::FskTx, verificados en la PC). CLAUDE.md §6:
//
//   RX  ADC continuo de IDF (esp_adc/adc_continuous.h, NO analogContinuous de Arduino) en
//       GPIO34 = ADC1_CH6, I2S0, formato TYPE1, atenuación 12 dB, 38 400 Hz. Una tarea en el
//       core 1, prioridad alta, lee los bloques del DMA (hart::adc_type1_extract), MIDE la tasa
//       real durante el primer segundo (hart::AdcRateMeter) y recién entonces configura
//       FskRx::Config::fs_in_hz con ella. Los bytes van a una cola para la App (core 0).
//   TX  GPTimer con alarma a 10 MHz / 260 = 38 461.5 Hz (38 400 exactos no salen de 80 MHz;
//       FskTx se configura con la tasa real, así 1200/2200 Hz y 1200 bps quedan exactos) e
//       ISR en IRAM: dac_ll_update_output_value() con FskTx::next() (entero, HART_IRAM).
//       No usa dac_continuous (comparte el I2S0 con el ADC). Secuencia (§6.4): DAC al centro,
//       TX_EN = 1, ~1 ms de centro, la trama; al terminar la ISR deja el DAC al centro, baja
//       TX_EN y para el timer. abort_tx() baja TX_EN de inmediato (§2.5).
//
// La escucha antes de hablar (§2.6) y el modo escucha (§2.7) los hace HartMaster: esta capa
// solo transmite cuando se lo piden.
#pragma once
#if defined(ARDUINO_ARCH_ESP32)
#include <atomic>
#include "driver/dac_oneshot.h"
#include "driver/gptimer.h"
#include "esp_adc/adc_continuous.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "../hal/console.h"
#include "../hal/hart_phy.h"
#include "../hart/adc_type1.h"
#include "../hart/hart.h"

namespace esp32hw {

class HartPhyEsp32 : public hal::HartPhy {
public:
  static const uint32_t TX_TIMER_HZ = 10000000;   // resolución del GPTimer
  static const uint32_t TX_ALARM = 260;            // 10 MHz / 260 = 38 461.5 Hz
  static const uint32_t RX_FRAME_BYTES = 256;      // un bloque del DMA: 128 muestras (3.3 ms)

  // Arranca DAC (al centro), GPTimer y ADC continuo con su tarea en el core 1, y espera
  // ~1 s a que la tasa del ADC quede medida. Cuenta por la consola lo que pasó.
  bool begin(hal::Console& con);
  bool rx_ready() const { return rx_ready_.load(); }
  bool tx_ready() const { return tx_ok_; }

  // hal::HartPhy
  bool send(const uint8_t* frame, size_t n) override;
  bool tx_busy() override { return busy_; }
  void abort_tx() override;
  bool read_byte(uint8_t& value, uint8_t& flags) override;
  bool carrier() override { return carrier_.load(); }
  float carrier_amplitude() override { return amp_.load(); }
  float adc_rate_hz() override;
  bool start_capture(size_t n) override;
  size_t read_capture(uint16_t* dst, size_t max) override;
  bool capturing() override;
  bool start_tone(uint16_t hz, uint32_t ms) override;
  bool set_modem(uint8_t dac_center, uint8_t dac_amplitude, uint16_t cd_on, uint16_t cd_off) override;

  // Diagnóstico (comando 'esp')
  float tx_rate_hz() const { return (float)TX_TIMER_HZ / (float)TX_ALARM; }
  uint32_t adc_overruns() const { return overruns_.load(); }
  uint32_t rx_bytes_dropped() const { return dropped_.load(); }
  uint32_t adc_read_errors() const { return read_errors_.load(); }
  const hart::Type1Stats& type1_stats() const { return stats_; }

private:
  enum class TxMode : uint8_t { FRAME, TONE };
  static void rx_task_(void* arg);
  void rx_loop_();
  void configure_rx_(float fs);
  void apply_tx_config_();
  void tx_begin_(TxMode mode);
  static bool on_alarm_(gptimer_handle_t t, const gptimer_alarm_event_data_t* e, void* ctx);
  static bool on_pool_ovf_(adc_continuous_handle_t h, const adc_continuous_evt_data_t* e, void* ctx);

  hal::Console* con_ = nullptr;
  // ---- RX (la tarea del core 1 es la única que toca rx_)
  adc_continuous_handle_t adc_ = nullptr;
  uint8_t adc_chan_ = 6;
  hart::FskRx rx_;
  hart::AdcRateMeter meter_;
  hart::Type1Stats stats_;
  QueueHandle_t q_ = nullptr;                       // (flags << 8) | byte, hacia la App
  std::atomic<bool> rx_ready_{false}, carrier_{false};
  std::atomic<float> amp_{0.0f}, rate_hz_{0.0f};
  std::atomic<uint32_t> overruns_{0}, dropped_{0}, read_errors_{0};
  // ajustes del módem que la tarea del core 1 aplica sin portadora
  std::atomic<bool> rx_cfg_pend_{false};
  std::atomic<uint16_t> cd_on_{0}, cd_off_{0};
  // captura cruda ('cap'): la tarea escribe, la App lee
  uint16_t* cap_buf_ = nullptr;
  std::atomic<uint32_t> cap_n_{0}, cap_written_{0};
  uint32_t cap_read_ = 0;
  // ---- TX (la ISR toca tx_, tone_*, lead_, busy_)
  bool tx_ok_ = false;
  dac_oneshot_handle_t dac_ = nullptr;
  gptimer_handle_t timer_ = nullptr;
  hart::FskTx tx_;
  uint8_t tx_buf_[300];
  volatile bool busy_ = false;
  volatile TxMode mode_ = TxMode::FRAME;
  volatile uint32_t lead_ = 0;
  volatile uint32_t tone_left_ = 0, tone_phase_ = 0, tone_inc_ = 0;
  volatile uint8_t center_ = 0, amplitude_ = 0;
  bool tx_cfg_pend_ = false;
  uint8_t new_center_ = 0, new_amplitude_ = 0;
};

}  // namespace esp32hw
#endif

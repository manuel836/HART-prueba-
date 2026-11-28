// hart_phy_esp32.cpp — ver hart_phy_esp32.h
#if defined(ARDUINO_ARCH_ESP32)
#include "hart_phy_esp32.h"
#include <Arduino.h>
#include <math.h>
#include <string.h>
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "hal/dac_ll.h"
#include "hal/gpio_ll.h"
#include "soc/gpio_struct.h"
#include "../../config.h"

namespace esp32hw {

// ~1 ms de DAC al centro con TX_EN ya en alto antes de la trama (§6.4)
static const uint32_t TX_LEAD_TICKS = 38;

// Seno de 256 puntos (amplitud 127) para el tono de prueba: en DRAM, lo lee la ISR
static int8_t DRAM_ATTR s_sine[256];

static inline uint8_t clamp_u8(int v) { return (uint8_t)(v < 0 ? 0 : (v > 255 ? 255 : v)); }

// ------------------------------------------------------------------ ISR
// 38 461.5 veces por segundo mientras se transmite. Solo enteros, nada de printf (§6.3).
bool IRAM_ATTR HartPhyEsp32::on_alarm_(gptimer_handle_t t, const gptimer_alarm_event_data_t*, void* ctx) {
  HartPhyEsp32& p = *static_cast<HartPhyEsp32*>(ctx);
  bool done = false;
  uint8_t v;
  if (p.lead_ > 0) {
    p.lead_ = p.lead_ - 1;
    v = p.center_;
  } else if (p.mode_ == TxMode::FRAME) {
    v = p.tx_.next();
    done = !p.tx_.busy();
  } else {
    int s = s_sine[p.tone_phase_ >> 24];
    v = clamp_u8((int)p.center_ + (s * (int)p.amplitude_) / 127);
    p.tone_phase_ = p.tone_phase_ + p.tone_inc_;
    p.tone_left_ = p.tone_left_ - 1;
    done = p.tone_left_ == 0;
  }
  dac_ll_update_output_value(DAC_CHAN_0, v);
  if (done) {
    dac_ll_update_output_value(DAC_CHAN_0, p.center_);         // DAC al centro
    gpio_ll_set_level(&GPIO, PIN_HART_TX_EN, 0);                // TX_EN en bajo (§2.5)
    gptimer_stop(t);
    p.busy_ = false;
  }
  return false;
}

// El DMA llenó el depósito del driver: la tarea del core 1 no alcanzó a leer
bool IRAM_ATTR HartPhyEsp32::on_pool_ovf_(adc_continuous_handle_t, const adc_continuous_evt_data_t*, void* ctx) {
  static_cast<HartPhyEsp32*>(ctx)->overruns_.fetch_add(1);
  return false;
}

// ------------------------------------------------------------------ arranque
bool HartPhyEsp32::begin(hal::Console& con) {
  con_ = &con;
  for (int i = 0; i < 256; i++) s_sine[i] = (int8_t)lroundf(127.0f * sinf(6.2831853f * (float)i / 256.0f));
  center_ = HART_DAC_CENTER;
  amplitude_ = HART_DAC_AMPLITUDE;
  cd_on_ = HART_CD_ON_COUNTS;
  cd_off_ = HART_CD_OFF_COUNTS;

  // ---- TX: DAC1 al centro (dac_oneshot enciende el canal y prepara GPIO25) y GPTimer
  dac_oneshot_config_t dc = {};
  dc.chan_id = DAC_CHAN_0;
  bool dac_ok = dac_oneshot_new_channel(&dc, &dac_) == ESP_OK;
  if (dac_ok) dac_oneshot_output_voltage(dac_, center_);
  gptimer_config_t tc = {};
  tc.clk_src = GPTIMER_CLK_SRC_DEFAULT;
  tc.direction = GPTIMER_COUNT_UP;
  tc.resolution_hz = TX_TIMER_HZ;
  bool tim_ok = gptimer_new_timer(&tc, &timer_) == ESP_OK;
  if (tim_ok) {
    gptimer_alarm_config_t ac = {};
    ac.alarm_count = TX_ALARM;
    ac.reload_count = 0;
    ac.flags.auto_reload_on_alarm = true;
    gptimer_event_callbacks_t cb = {};
    cb.on_alarm = on_alarm_;
    tim_ok = gptimer_set_alarm_action(timer_, &ac) == ESP_OK &&
             gptimer_register_event_callbacks(timer_, &cb, this) == ESP_OK && gptimer_enable(timer_) == ESP_OK;
  }
  hart::FskTx::Config t;
  t.fs_hz = (uint32_t)lroundf(tx_rate_hz());          // la tasa REAL del timer
  t.center = center_;
  t.amplitude = amplitude_;
  t.lead_bits = HART_TX_LEAD_BITS;
  t.tail_bits = HART_TX_TAIL_BITS;
  tx_.configure(t);
  tx_ok_ = dac_ok && tim_ok;
  digitalWrite(PIN_HART_TX_EN, LOW);
  if (!tx_ok_) con.printf("[hart] ERROR: no arranco el TX (%s): la placa no podra transmitir\n",
                          !dac_ok ? "DAC1 en GPIO25" : "GPTimer");

  // ---- RX: ADC continuo en GPIO34 (ADC1_CH6), TYPE1, 12 dB, 38 400 Hz, tarea en el core 1
  q_ = xQueueCreate(256, sizeof(uint16_t));
  adc_unit_t unit = ADC_UNIT_1;
  adc_channel_t chan = ADC_CHANNEL_6;
  bool adc_ok = q_ && adc_continuous_io_to_channel(PIN_HART_RX_ADC, &unit, &chan) == ESP_OK && unit == ADC_UNIT_1;
  adc_chan_ = (uint8_t)chan;
  if (adc_ok) {
    adc_continuous_handle_cfg_t hc = {};
    hc.max_store_buf_size = 4096;
    hc.conv_frame_size = RX_FRAME_BYTES;
    adc_ok = adc_continuous_new_handle(&hc, &adc_) == ESP_OK;
  }
  if (adc_ok) {
    adc_digi_pattern_config_t pat = {};
    pat.atten = ADC_ATTEN_DB_12;
    pat.channel = adc_chan_;
    pat.unit = ADC_UNIT_1;
    pat.bit_width = ADC_BITWIDTH_12;
    adc_continuous_config_t cc = {};
    cc.pattern_num = 1;
    cc.adc_pattern = &pat;
    cc.sample_freq_hz = HART_ADC_FS_HZ;
    cc.conv_mode = ADC_CONV_SINGLE_UNIT_1;
    cc.format = ADC_DIGI_OUTPUT_FORMAT_TYPE1;
    adc_continuous_evt_cbs_t cbs = {};
    cbs.on_pool_ovf = on_pool_ovf_;
    adc_ok = adc_continuous_config(adc_, &cc) == ESP_OK &&
             adc_continuous_register_event_callbacks(adc_, &cbs, this) == ESP_OK &&
             adc_continuous_start(adc_) == ESP_OK;
  }
  if (adc_ok)
    adc_ok = xTaskCreatePinnedToCore(rx_task_, "hart_rx", 4096, this, configMAX_PRIORITIES - 4, nullptr, 1) == pdPASS;
  if (!adc_ok) {
    con.printf("[hart] ERROR: no arranco el ADC continuo en GPIO%d: la placa no podra recibir HART\n", PIN_HART_RX_ADC);
    return false;
  }
  // La tasa real del ADC: el primer segundo solo se mide (§6.2)
  for (int i = 0; i < 150 && !rx_ready_.load(); i++) vTaskDelay(pdMS_TO_TICKS(10));
  float fs = rate_hz_.load();
  if (rx_ready_.load())
    con.printf("[hart] ADC continuo en GPIO%d: %.0f Hz medidos (nominal %d, %+.2f %%); TX a %.1f Hz\n",
               PIN_HART_RX_ADC, fs, HART_ADC_FS_HZ, (fs / HART_ADC_FS_HZ - 1.0f) * 100.0f, tx_rate_hz());
  else
    con.printf("[hart] ERROR: la tasa del ADC no es plausible (%.0f Hz medidos, nominal %d): no se demodula\n", fs,
               HART_ADC_FS_HZ);
  return rx_ready_.load() && tx_ok_;
}

// ------------------------------------------------------------------ RX (core 1)
void HartPhyEsp32::rx_task_(void* arg) { static_cast<HartPhyEsp32*>(arg)->rx_loop_(); }

void HartPhyEsp32::configure_rx_(float fs) {
  hart::FskRx::Config rc;
  rc.fs_in_hz = fs;
  rc.decim = HART_RX_DECIM;
  rc.cd_on = cd_on_.load();
  rc.cd_off = cd_off_.load();
  rx_.configure(rc);
  rx_.set_callbacks(
      [](void* ctx, uint8_t v, uint8_t fl) {
        HartPhyEsp32& p = *static_cast<HartPhyEsp32*>(ctx);
        uint16_t w = (uint16_t)((fl << 8) | v);
        if (xQueueSend(p.q_, &w, 0) != pdTRUE) p.dropped_.fetch_add(1);
      },
      [](void* ctx, bool on) { static_cast<HartPhyEsp32*>(ctx)->carrier_.store(on); }, this);
}

void HartPhyEsp32::rx_loop_() {
  static uint8_t buf[RX_FRAME_BYTES];
  static uint16_t s[RX_FRAME_BYTES / 2];
  meter_.reset((uint64_t)esp_timer_get_time());
  for (;;) {
    uint32_t got = 0;
    esp_err_t e = adc_continuous_read(adc_, buf, sizeof buf, &got, 50);
    if (e != ESP_OK) {
      if (e != ESP_ERR_TIMEOUT) read_errors_.fetch_add(1);
      continue;
    }
    size_t n = hart::adc_type1_extract(buf, got, adc_chan_, HART_ADC_SWAP_PAIRS != 0, s, sizeof s / sizeof s[0],
                                       &stats_);
    meter_.add((uint32_t)n, (uint64_t)esp_timer_get_time());
    if (meter_.ready()) rate_hz_.store(meter_.hz());
    if (!rx_ready_.load()) {
      // El demodulador no recibe NADA hasta tener la tasa medida (sin configurar no sirve)
      if (meter_.ready() && hart::adc_rate_plausible(meter_.hz(), (float)HART_ADC_FS_HZ)) {
        configure_rx_(meter_.hz());
        rx_ready_.store(true);
      }
    } else {
      if (rx_cfg_pend_.load() && !rx_.carrier()) {      // nuevos umbrales: sin portadora
        configure_rx_(rx_.config().fs_in_hz);
        rx_cfg_pend_.store(false);
      }
      rx_.push(s, n);
      amp_.store(rx_.amplitude());
    }
    // Captura cruda: solo mientras haya lugar; la App la va sacando con read_capture()
    uint32_t total = cap_n_.load(), w = cap_written_.load();
    if (w < total && cap_buf_) {
      uint32_t k = (uint32_t)n;
      if (k > total - w) k = total - w;
      memcpy(cap_buf_ + w, s, k * sizeof(uint16_t));
      cap_written_.store(w + k);
    }
  }
}

bool HartPhyEsp32::read_byte(uint8_t& value, uint8_t& flags) {
  uint16_t w = 0;
  if (!q_ || xQueueReceive(q_, &w, 0) != pdTRUE) return false;
  value = (uint8_t)(w & 0xFF);
  flags = (uint8_t)(w >> 8);
  return true;
}

float HartPhyEsp32::adc_rate_hz() {
  float f = rate_hz_.load();
  return f > 0.0f ? f : (float)HART_ADC_FS_HZ;
}

// ------------------------------------------------------------------ captura
bool HartPhyEsp32::start_capture(size_t n) {
  if (!rx_ready_.load() || n == 0 || capturing()) return false;
  cap_n_.store(0);                                      // la tarea deja de copiar
  if (cap_buf_) { heap_caps_free(cap_buf_); cap_buf_ = nullptr; }
  cap_buf_ = (uint16_t*)heap_caps_malloc(n * sizeof(uint16_t), MALLOC_CAP_8BIT);
  if (!cap_buf_) {
    if (con_)
      con_->printf("[hart] no hay memoria para %u muestras (%u KB libres en un bloque): usa 'cap 1'\n", (unsigned)n,
                   (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) / 1024));
    return false;
  }
  cap_read_ = 0;
  cap_written_.store(0);
  cap_n_.store((uint32_t)n);                            // y a partir de aquí copia
  return true;
}

size_t HartPhyEsp32::read_capture(uint16_t* dst, size_t max) {
  uint32_t w = cap_written_.load();
  size_t k = 0;
  while (k < max && cap_read_ < w) dst[k++] = cap_buf_[cap_read_++];
  uint32_t total = cap_n_.load();
  if (total && cap_read_ == total && w == total) {      // ya salió todo: se libera la memoria
    cap_n_.store(0);
    heap_caps_free(cap_buf_);
    cap_buf_ = nullptr;
  }
  return k;
}

bool HartPhyEsp32::capturing() { return cap_written_.load() < cap_n_.load(); }

// ------------------------------------------------------------------ TX
void HartPhyEsp32::apply_tx_config_() {
  if (!tx_cfg_pend_ || busy_) return;
  hart::FskTx::Config t = tx_.config();
  t.center = new_center_;
  t.amplitude = new_amplitude_;
  tx_.configure(t);
  center_ = new_center_;
  amplitude_ = new_amplitude_;
  tx_cfg_pend_ = false;
  if (dac_) dac_oneshot_output_voltage(dac_, center_);
}

void HartPhyEsp32::tx_begin_(TxMode mode) {
  mode_ = mode;
  lead_ = TX_LEAD_TICKS;
  busy_ = true;
  dac_ll_update_output_value(DAC_CHAN_0, center_);      // 1) DAC al centro
  digitalWrite(PIN_HART_TX_EN, HIGH);                    // 2) TX_EN = 1 (la ISR lo baja al terminar)
  gptimer_set_raw_count(timer_, 0);                      // 3) ~1 ms de centro y la trama
  if (gptimer_start(timer_) != ESP_OK) abort_tx();
}

bool HartPhyEsp32::send(const uint8_t* frame, size_t n) {
  if (!tx_ok_ || busy_ || !frame || n == 0 || n > sizeof tx_buf_) return false;
  apply_tx_config_();
  memcpy(tx_buf_, frame, n);
  if (!tx_.start(tx_buf_, n)) return false;
  tx_begin_(TxMode::FRAME);
  return true;
}

bool HartPhyEsp32::start_tone(uint16_t hz, uint32_t ms) {
  if (!tx_ok_ || busy_ || hz < 300 || hz > 5000 || ms == 0) return false;
  apply_tx_config_();
  float fs = tx_rate_hz();
  tone_inc_ = (uint32_t)(((uint64_t)hz << 32) / (uint64_t)lroundf(fs));
  tone_phase_ = 0;
  tone_left_ = (uint32_t)((uint64_t)ms * (uint64_t)lroundf(fs) / 1000u);
  tx_begin_(TxMode::TONE);
  return true;
}

void HartPhyEsp32::abort_tx() {
  if (timer_) gptimer_stop(timer_);                      // (si ya estaba parado, no pasa nada)
  digitalWrite(PIN_HART_TX_EN, LOW);                     // de inmediato (§2.5)
  dac_ll_update_output_value(DAC_CHAN_0, center_);
  tx_.abort();
  tone_left_ = 0;
  lead_ = 0;
  busy_ = false;
}

bool HartPhyEsp32::set_modem(uint8_t dac_center, uint8_t dac_amplitude, uint16_t cd_on, uint16_t cd_off) {
  new_center_ = dac_center;
  new_amplitude_ = dac_amplitude;
  tx_cfg_pend_ = true;
  apply_tx_config_();                                    // ya, si no está transmitiendo
  cd_on_.store(cd_on);
  cd_off_.store(cd_off);
  if (rx_ready_.load()) rx_cfg_pend_.store(true);       // la tarea del core 1 lo aplica sin portadora
  return true;
}

}  // namespace esp32hw
#endif

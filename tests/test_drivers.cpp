// test_drivers.cpp — Lo portable de los drivers del ESP32 (S6), con vectores conocidos:
//   * bloques del DMA del ADC continuo en formato TYPE1 (canal y dato, pares intercambiados);
//   * la tasa real del ADC medida contra el reloj;
//   * de punta a punta: una trama del FskTx pasada por bloques TYPE1 (con el reloj del ADC
//     1.5 % fuera) se decodifica con la tasa medida, como lo hará hart_phy_esp32;
//   * registros del ADS1115 contra el datasheet (TI SBAS444: config por defecto 0x8583).
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#include "../firmware/hart_diy/config.h"
#include "../firmware/hart_diy/src/hart/adc_type1.h"
#include "../firmware/hart_diy/src/hart/ads1115.h"
#include "../firmware/hart_diy/src/hart/hart.h"

static int g_ok = 0, g_fail = 0;
#define CHECK(c) do { if (c) g_ok++; else { g_fail++; std::printf("  FALLA %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static void put_word(std::vector<uint8_t>& b, uint16_t w) {
  b.push_back((uint8_t)(w & 0xFF));
  b.push_back((uint8_t)(w >> 8));
}

static void test_type1() {
  std::printf("== ADC continuo: bloques TYPE1 del DMA (canal 6 = GPIO34)\n");
  std::vector<uint8_t> b;
  for (uint16_t w : {0x6123, 0x6FFF, 0x6000, 0x7ABC, 0x6800}) put_word(b, w);
  uint16_t out[8];
  hart::Type1Stats st;
  size_t n = hart::adc_type1_extract(b.data(), b.size(), 6, false, out, 8, &st);
  CHECK(n == 4 && out[0] == 0x123 && out[1] == 0xFFF && out[2] == 0x000 && out[3] == 0x800);
  CHECK(st.samples == 4 && st.other_channel == 1 && st.odd_bytes == 0);
  b.push_back(0x55);                                       // un byte suelto
  hart::adc_type1_extract(b.data(), b.size(), 6, false, out, 8, &st);
  CHECK(st.odd_bytes == 1);
  // no se pasa de max
  CHECK(hart::adc_type1_extract(b.data(), 10, 6, false, out, 2, nullptr) == 2);
  // Pares intercambiados: el DMA entrega 1, 0, 3, 2: se recupera 0, 1, 2, 3
  std::vector<uint8_t> s;
  for (uint16_t v : {11, 10, 13, 12, 15, 14}) put_word(s, (uint16_t)(0x6000 | v));
  n = hart::adc_type1_extract(s.data(), s.size(), 6, true, out, 8, nullptr);
  CHECK(n == 6 && out[0] == 10 && out[1] == 11 && out[2] == 12 && out[3] == 13 && out[4] == 14 && out[5] == 15);
  // número impar de palabras: la última queda en su lugar
  put_word(s, 0x6010);
  n = hart::adc_type1_extract(s.data(), s.size(), 6, true, out, 8, nullptr);
  CHECK(n == 7 && out[5] == 15 && out[6] == 0x010);
}

static void test_rate_meter() {
  std::printf("== Tasa real del ADC (ventanas de 1 s)\n");
  hart::AdcRateMeter m;
  uint64_t t = 0;
  m.add(128, t);                                           // la primera solo marca el inicio
  CHECK(!m.ready() && m.hz() == 0.0f);
  // bloques de 128 muestras a 38 400 Hz: uno cada 3 333.3 µs
  double ti = 0;
  for (int i = 0; i < 400; i++) {
    ti += 128.0 * 1e6 / 38400.0;
    m.add(128, (uint64_t)ti);
  }
  CHECK(m.ready() && std::fabs(m.hz() - 38400.0f) < 38400.0f * 0.002f);
  // el reloj del ADC 1.5 % rápido: se mide 1.5 % más
  hart::AdcRateMeter f;
  ti = 0;
  f.reset(0);
  for (int i = 0; i < 700; i++) {
    ti += 128.0 * 1e6 / (38400.0 * 1.015);
    f.add(128, (uint64_t)ti);
  }
  CHECK(f.windows() == 2 && std::fabs(f.hz() / 38400.0f - 1.015f) < 0.002f);
  CHECK(hart::adc_rate_plausible(38400.0f * 1.015f, 38400.0f) && hart::adc_rate_plausible(36000.0f, 38400.0f));
  CHECK(!hart::adc_rate_plausible(30000.0f, 38400.0f) && !hart::adc_rate_plausible(0.0f, 38400.0f));
  CHECK(!hart::adc_rate_plausible(NAN, 38400.0f));
}

// De punta a punta: FskTx -> lazo -> ADC (reloj +1.5 %) -> bloques TYPE1 intercambiados ->
// adc_type1_extract -> FskRx configurado con la tasa MEDIDA
struct Rx {
  hart::FrameParser parser;
  hart::Frame frame;
  int frames = 0;
};
static void test_end_to_end() {
  std::printf("== De punta a punta: trama -> ADC con reloj 1.5 %% rapido -> bloques TYPE1 -> FskRx con la tasa medida\n");
  const double fs_real = HART_ADC_FS_HZ * 1.015;
  // La señal en el lazo, muestreada por el ADC real (interpolando la del modulador a 38.4 kHz)
  hart::FskTx tx;
  hart::FskTx::Config tc;
  tc.fs_hz = HART_DAC_FS_HZ;
  tc.center = 128;
  tc.amplitude = 127;
  tx.configure(tc);
  uint8_t data[20];
  for (int i = 0; i < 20; i++) data[i] = (uint8_t)(i * 37 + 5);
  uint8_t fr[64];
  size_t n = hart::build_frame(fr, sizeof fr, 5, hart::FrameType::STX, hart::Address::polling(0, false), 17, data, 20);
  tx.start(fr, n);
  std::vector<float> lazo(48000, 0.0f);                    // 1.25 s de silencio antes (la medición de la tasa)
  while (tx.busy()) lazo.push_back(((int)tx.next() - 128) / 127.0f);
  lazo.insert(lazo.end(), 4000, 0.0f);                     // y después
  std::vector<uint16_t> adc;
  for (double t = 0; t < (double)lazo.size() - 1; t += HART_DAC_FS_HZ / fs_real) {
    size_t i = (size_t)t;
    float f = (float)(t - (double)i);
    float v = lazo[i] + (lazo[i + 1] - lazo[i]) * f;
    adc.push_back((uint16_t)std::lround(1640.0f + 300.0f * v));   // ~1.32 V y ~360 mVpp en el lazo
  }
  // El DMA: bloques de 128 muestras, palabras TYPE1 del canal 6, de dos en dos intercambiadas
  hart::AdcRateMeter meter;
  meter.reset(0);
  std::vector<std::vector<uint8_t>> blocks;
  for (size_t i = 0; i + 128 <= adc.size(); i += 128) {
    std::vector<uint8_t> b;
    for (size_t j = 0; j < 128; j += 2) {
      put_word(b, (uint16_t)(0x6000 | adc[i + j + 1]));
      put_word(b, (uint16_t)(0x6000 | adc[i + j]));
    }
    blocks.push_back(b);
  }
  // Primero se mide la tasa (como al arrancar): el reloj en µs avanza 128/fs_real por bloque
  double t_us = 0;
  for (size_t i = 0; i < blocks.size(); i++) {
    t_us += 128.0 * 1e6 / fs_real;
    meter.add(128, (uint64_t)t_us);
  }
  CHECK(meter.ready() && std::fabs(meter.hz() / (float)fs_real - 1.0f) < 0.002f);
  hart::FskRx rx;
  hart::FskRx::Config rc;
  rc.fs_in_hz = meter.hz();
  rc.decim = HART_RX_DECIM;
  rc.cd_on = HART_CD_ON_COUNTS;
  rc.cd_off = HART_CD_OFF_COUNTS;
  if (!rx.configure(rc)) { CHECK(false); return; }       // sin configurar, FskRx no debe recibir muestras
  Rx r;
  rx.set_callbacks([](void* ctx, uint8_t b, uint8_t fl) { Rx& q = *static_cast<Rx*>(ctx); if (q.parser.push(b, fl, q.frame)) q.frames++; },
                   [](void* ctx, bool on) { if (!on) static_cast<Rx*>(ctx)->parser.carrier_lost(); }, &r);
  uint16_t out[128];
  for (const auto& b : blocks) {
    size_t k = hart::adc_type1_extract(b.data(), b.size(), 6, true, out, 128, nullptr);
    for (size_t i = 0; i < k; i++) rx.push((float)out[i]);
  }
  CHECK(r.frames == 1 && r.frame.command == 17 && r.frame.byte_count == 20 && std::memcmp(r.frame.data, data, 20) == 0);
}

static void test_ads1115() {
  std::printf("== ADS1115: registros contra el datasheet\n");
  using namespace hart::ads1115;
  uint8_t pga = 9, dr = 9;
  CHECK(pga_code(6.144f, pga) && pga == 0);
  CHECK(pga_code(2.048f, pga) && pga == 2);
  CHECK(pga_code(MEAS_FSR_MA_V, pga) && pga == 5);   // ±0.256 V: el shunt
  CHECK(!pga_code(1.5f, pga));
  CHECK(dr_code(128, dr) && dr == 4);
  CHECK(dr_code(860, dr) && dr == 7 && dr_code(8, dr) && dr == 0);
  CHECK(!dr_code(100, dr));
  // El valor por defecto del registro de configuración (datasheet): AIN0-AIN1, ±2.048 V,
  // single-shot, 128 SPS, comparador apagado
  CHECK(config_single_shot(MUX_AIN0_AIN1, 2, 4) == 0x8583);
  // Lo que usa la placa: shunt (AIN0-AIN1, ±0.256 V) y bornes (AIN2-AIN3, ±2.048 V)
  CHECK(config_single_shot(MUX_AIN0_AIN1, 5, 4) == 0x8B83);
  CHECK(config_single_shot(MUX_AIN2_AIN3, 2, 4) == 0xB583);
  CHECK(conversion_done(0x8583) && !conversion_done(0x0583));
  CHECK(counts(0x7F, 0xFF) == 32767 && counts(0x80, 0x00) == -32768 && counts(0xFF, 0xFE) == -2);
  CHECK(conversion_us(128) == 8693 && conversion_us(0) == 0);
  // 20 mA en el shunt de 10 Ω con PGA ±0.256 V = 25 600 cuentas (0.78 µA por cuenta)
  hart::MeasCal cal;
  CHECK(std::fabs(hart::shunt_counts_to_ma(25600, MEAS_FSR_MA_V, cal) - 20.0f) < 0.001f);
}

int main() {
  test_type1();
  test_rate_meter();
  test_end_to_end();
  test_ads1115();
  std::printf("\nRESULTADO (drivers): %d verificaciones OK, %d fallas\n", g_ok, g_fail);
  return g_fail == 0 ? 0 : 1;
}

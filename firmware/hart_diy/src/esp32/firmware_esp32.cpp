// firmware_esp32.cpp — ver firmware_esp32.h
#if defined(ARDUINO_ARCH_ESP32)
#include "firmware_esp32.h"
#include <Arduino.h>
#include <new>
#include "esp_heap_caps.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "../../config.h"
#include "../app/api.h"
#include "../app/app.h"
#include "../app/core_selftest.h"
#include "../app/line_log.h"
#include "../app/write_service.h"
#include "board_esp32.h"
#include "hart_phy_esp32.h"
#include "kv_nvs.h"
#include "meas_ads1115.h"
#include "web_esp32.h"
#include "worker_freertos.h"

namespace hart_diy {

static const BaseType_t APP_CORE = 0;          // WiFi, web, medición y la App (§6.7)
static const uint32_t APP_STACK = 12288;
static const UBaseType_t APP_PRIO = 2;

// Estáticos: lo que toca el hardware y la ISR (pequeño)
static esp32hw::BoardEsp32 g_board;
static esp32hw::ClockEsp32 g_clock;
static esp32hw::ConsoleSerial g_serial;
static esp32hw::KvNvs g_kv;
static esp32hw::MeasAds1115 g_ads;
static esp32hw::HartPhyEsp32 g_phy;
static esp32hw::WorkerFreeRtos g_worker(APP_CORE);

// La App y sus bitácoras (~60 KB) y el búfer de la API (24 KB) se piden al heap UNA vez al
// arrancar: en el ESP32 los estáticos (.bss) no caben en su segmento de DRAM junto a WiFi.
// Mismo orden que la placa virtual (sim/placa_virtual.cpp, struct Firmware).
static const size_t API_BUF = 24 * 1024;
struct Parts {
  explicit Parts(char* api_buf)
      : con(g_serial, messages, g_clock), app(g_board, g_ads, g_clock, g_kv, con), master(g_phy),
        svc(master, cache, con), modem(master, g_phy, con), writer(app, master, svc, cache, con),
        api(app, api_buf, API_BUF), web(api) {}
  app::MessageLog messages;
  app::FrameLog frames;
  app::LogConsole con;            // la bitácora de la página ve lo mismo que el monitor serie
  app::App app;
  app::HartMaster master;
  app::DeviceCache cache;
  app::HartService svc;
  app::ModemTools modem;
  app::WriteService writer;
  app::Api api;
  esp32hw::WebEsp32 web;
};
static Parts* g = nullptr;
static TaskHandle_t g_app_task = nullptr;
static bool g_kv_ok = false, g_core_ok = false;

static uint32_t micros_u32() { return (uint32_t)micros(); }

// 'esp': lo que importa en el banco (H1): memoria, pila, ADC, TX, ADS1115, WiFi
static void cmd_esp(void*, int, char**) {
  hal::Console& c = g->con;
  c.printf("[esp] app %s, nucleo %s, IDF %s, reinicio: %d\n", HART_DIY_APP_VERSION, HART_CORE_VERSION,
           esp_get_idf_version(), (int)esp_reset_reason());
  c.printf("[esp] memoria: %lu bytes libres (minimo %lu), bloque mayor %lu; pila libre de la tarea app: %lu bytes\n",
           (unsigned long)heap_caps_get_free_size(MALLOC_CAP_8BIT),
           (unsigned long)heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT),
           (unsigned long)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT),
           (unsigned long)(g_app_task ? uxTaskGetStackHighWaterMark(g_app_task) : 0));
  const hart::Type1Stats& t = g_phy.type1_stats();
  c.printf("[esp] ADC GPIO%d: %s, %.0f Hz medidos; %lu muestras, %lu de otro canal, %lu desbordes del DMA, "
           "%lu errores de lectura, %lu bytes perdidos en la cola\n",
           PIN_HART_RX_ADC, g_phy.rx_ready() ? "demodulando" : "SIN DEMODULAR", g_phy.adc_rate_hz(),
           (unsigned long)t.samples, (unsigned long)t.other_channel, (unsigned long)g_phy.adc_overruns(),
           (unsigned long)g_phy.adc_read_errors(), (unsigned long)g_phy.rx_bytes_dropped());
  c.printf("[esp] TX: %s, GPTimer a %.1f Hz; ADS1115: %s (%lu errores de I2C); NVS: %s; WiFi: %d telefono(s), "
           "%lu peticiones\n",
           g_phy.tx_ready() ? "listo" : "NO ARRANCO", g_phy.tx_rate_hz(), g_ads.present() ? "presente" : "NO CONTESTA",
           (unsigned long)g_ads.errors(), g_kv_ok ? "ok" : "NO ARRANCO", g->web.clients(),
           (unsigned long)g->web.requests());
  c.printf("[esp] autoprueba del nucleo al arrancar: %s\n", g_core_ok ? "OK" : "FALLA");
}

// En el core 0 (§6.5, §6.7): NVS, ADS1115 por I2C, la autoprueba, la App y el WiFi
static void init_core0() {
  hal::Console& con = g->con;
  g_kv_ok = g_kv.begin();
  g_kv.set_tx_guard([](void*) { return g_phy.tx_busy(); }, nullptr);
  if (!g_kv_ok) con.write("[placa] ERROR: NVS no arranco: se usan los ajustes de fabrica y no se guardara nada\n");
  if (!g_ads.begin())
    con.write("[placa] ERROR: el ADS1115 no contesta en 0x48 (GPIO21/22): sin medicion no se cierra K1\n");
  g_core_ok = app::core_selftest(con, micros_u32).ok;   // el núcleo en ESTE chip, sin tocar el lazo
  g_worker.begin();
  g->writer.attach_worker(g_worker);
  g->svc.set_frame_log(&g->frames);
  g->api.set_logs(&g->messages, &g->frames);
  g->app.attach_hart(g->master, g->svc);
  g->app.attach_modem(g->modem);
  g->app.attach_writer(g->writer);
  g->app.begin();                  // K1 abierto otra vez, calibración y ajustes de NVS
  g->app.commands().add("esp", "esp", "estado del ESP32: memoria, ADC, TX, ADS1115, WiFi", cmd_esp, nullptr);
  const app::Settings& s = g->app.settings();
  g->web.begin(s.wifi_ssid, s.wifi_pass, s.default_pass(), con);
  con.write("Listo: escribe 'help' para ver los comandos\n");
}

static void app_task(void*) {
  init_core0();
  for (;;) {
    g->app.tick();
    g->web.handle();
    vTaskDelay(1);                 // 1 ms: deja correr al IDLE del core 0 (vigilante de tareas)
  }
}

void setup() {                     // la loopTask de Arduino: core 1
  esp32hw::safe_outputs_now();     // LO PRIMERO: K1 (GPIO19) y TX_EN (GPIO33) en bajo
  g_serial.begin(115200);
  g_board.begin();                 // GPIO18 con pull-up, LED
  char* api_buf = (char*)heap_caps_malloc(API_BUF, MALLOC_CAP_8BIT);
  g = api_buf ? new (std::nothrow) Parts(api_buf) : nullptr;
  if (!g) {                        // sin memoria no hay App: K1 y TX_EN quedan en bajo
    g_serial.write("[placa] ERROR: no hay memoria para la aplicacion\n");
    return;
  }
  hal::Console& con = g->con;
  con.printf("\nComunicador HART DIY %s (nucleo %s)\n", HART_DIY_APP_VERSION, HART_CORE_VERSION);
  con.write("NO USAR EN AREAS CLASIFICADAS NI DEL LADO DE CAMPO DE BARRERAS IS\n");
  con.printf("Pines: RX ADC=GPIO%d  TX DAC=GPIO%d  TX_EN=GPIO%d  K1=GPIO%d  ESCRITURA=GPIO%d  LED=GPIO%d\n",
             PIN_HART_RX_ADC, PIN_HART_TX_DAC, PIN_HART_TX_EN, PIN_RELAY, PIN_WRITE_ENABLE, PIN_LED_STATUS);
  // El módem aquí, en el core 1: la tarea de RX y la ISR del GPTimer quedan en este core (§5)
  g_phy.begin(con);                // ~1 s: mide la tasa real del ADC
  if (xTaskCreatePinnedToCore(app_task, "app", APP_STACK, nullptr, APP_PRIO, &g_app_task, APP_CORE) != pdPASS)
    con.write("[placa] ERROR: no se pudo crear la tarea de la App\n");
}

void loop() {
  vTaskDelete(nullptr);            // la App vive en su tarea del core 0; la loopTask sobra
}

}  // namespace hart_diy
#endif

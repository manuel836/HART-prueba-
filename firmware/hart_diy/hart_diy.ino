// hart_diy.ino — Comunicador HART DIY v2 "todo en uno" (ESP32 DevKit V1 en la placa de hardware/).
//
// ESTADO: prueba de humo (S0 de la Ruta A; H1 cuando ya haya un ESP32). NO toca el lazo:
//   - imprime la configuración,
//   - corre en el propio ESP32 un lazo modulador -> demodulador en memoria
//     (mismo núcleo verificado en PC) y mide cuánto CPU usa por muestra.
// Lo siguiente (placa virtual, maestro HART, web, drivers del ESP32) lo implementa
// Claude Code siguiendo docs/PLAN.md: primero en simulación, después en hardware.
#include <Arduino.h>
#include "config.h"
#include "src/hart/hart.h"

using namespace hart;

static FskTx g_tx;
static FskRx g_rx;
static FrameParser g_parser;
static Frame g_frame;
static volatile int g_frames = 0;

static void on_byte(void*, uint8_t b, uint8_t flags) {
  if (g_parser.push(b, flags, g_frame)) {
    static char txt[600];
    describe_frame(g_frame, txt, sizeof txt);
    Serial.printf("  trama: %s\n", txt);
    g_frames++;
  }
}
static void on_carrier(void*, bool on) {
  digitalWrite(PIN_LED_STATUS, on ? HIGH : LOW);
  if (!on) g_parser.carrier_lost();
}

void setup() {
  Serial.begin(115200);
  delay(300);
  // Lo primero: relevador K1 en reposo (sin 24 V en bornes) y switch de TX abierto
  pinMode(PIN_RELAY, OUTPUT);
  digitalWrite(PIN_RELAY, LOW);
  pinMode(PIN_HART_TX_EN, OUTPUT);
  digitalWrite(PIN_HART_TX_EN, LOW);           // switch de TX abierto: la placa no carga el lazo
  pinMode(PIN_LED_STATUS, OUTPUT);
  pinMode(PIN_WRITE_ENABLE, INPUT_PULLUP);     // SW1-1 ESCRITURA: ON = a GND

  Serial.printf("\nComunicador HART DIY - nucleo v%s - prueba de humo\n", HART_CORE_VERSION);
  Serial.printf("Pines: RX ADC=GPIO%d  TX DAC=GPIO%d  TX_EN=GPIO%d  LED=GPIO%d\n",
                PIN_HART_RX_ADC, PIN_HART_TX_DAC, PIN_HART_TX_EN, PIN_LED_STATUS);
  Serial.printf("Rele K1: GPIO%d (en reposo)  ESCRITURA (SW1-1): GPIO%d = %s\n", PIN_RELAY, PIN_WRITE_ENABLE,
                digitalRead(PIN_WRITE_ENABLE) == LOW ? "ON" : "OFF");
  Serial.printf("Escritura HART: %s\n", HART_ALLOW_WRITES ? "compilada (ademas requiere SW1-1 en ON y confirmacion)"
                                                           : "bloqueada en compilacion (solo lectura)");

  FskTx::Config tc; tc.fs_hz = HART_DAC_FS_HZ; tc.center = HART_DAC_CENTER; tc.amplitude = HART_DAC_AMPLITUDE;
  g_tx.configure(tc);
  FskRx::Config rc; rc.fs_in_hz = HART_ADC_FS_HZ; rc.decim = HART_RX_DECIM; rc.cd_on = 30; rc.cd_off = 20;
  if (!g_rx.configure(rc)) Serial.println("ERROR: configuracion del demodulador");
  g_rx.set_callbacks(on_byte, on_carrier, nullptr);

  // Trama de prueba: comando 0 a la direccion de sondeo 0 (como lo mandaria el maestro)
  static uint8_t req[32];
  size_t n = build_frame(req, sizeof req, HART_DEFAULT_PREAMBLES, FrameType::STX,
                         Address::polling(0, HART_PRIMARY_MASTER), CMD_READ_UNIQUE_ID, nullptr, 0);
  Serial.print("Trama cmd 0: ");
  for (size_t i = 0; i < n; i++) Serial.printf("%02X ", req[i]);
  Serial.println();

  // Lazo en memoria: DAC (8 bits) -> "ADC" (12 bits) -> demodulador
  g_tx.start(req, n);
  uint32_t samples = 0, t_dsp = 0;
  for (int i = 0; i < 400; i++) g_rx.push((float)(HART_DAC_CENTER * 16));
  while (g_tx.busy()) {
    float x = (float)g_tx.next() * 16.0f;
    uint32_t t0 = micros();
    g_rx.push(x);
    t_dsp += micros() - t0;
    samples++;
  }
  for (int i = 0; i < 800; i++) g_rx.push((float)(HART_DAC_CENTER * 16));
  Serial.printf("Muestras: %u, tiempo DSP total %u us -> %.2f us/muestra (presupuesto 26 us a 38.4 kHz)\n",
                (unsigned)samples, (unsigned)t_dsp, samples ? (float)t_dsp / samples : 0.0f);
  Serial.printf("Resultado: %s\n", g_frames == 1 ? "OK, la trama se decodifico" : "FALLA");
}

void loop() {
  delay(1000);
}

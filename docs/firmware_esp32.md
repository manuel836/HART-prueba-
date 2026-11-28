# El firmware en el ESP32 (S6)

El sketch `firmware/hart_diy/hart_diy.ino` arma en el ESP32 la **misma aplicación** que la placa
virtual (`sim/placa_virtual.cpp`):

- `src/hart/`: el núcleo HART;
- `src/app/`: la App, el maestro, la escritura con candados y la API.

Cambia solo lo que hay debajo: los adaptadores de `src/esp32/` sobre las interfaces de
`src/hal/`. En la Ruta A solo se **compila** (`arduino-cli compile --fqbn esp32:esp32:esp32
firmware/hart_diy`, como el CI); se prueba en el banco en H1.

## 1. Archivos

| Archivo | Interfaz | Qué hace |
|---|---|---|
| `src/esp32/board_esp32.*` | `BoardIO`, `Clock`, `Console` | GPIO19 (K1) y GPIO33 (TX_EN) en bajo antes que nada; GPIO18 con `INPUT_PULLUP`; LED en GPIO2; `millis()`; Serial a 115 200 |
| `src/esp32/kv_nvs.*` | `KvStore` | NVS (`Preferences`, espacio `hartdiy`). Cada escritura espera a que no haya una trama en el aire (ver §4) |
| `src/esp32/meas_ads1115.*` | `MeasIO` | Wire a 100 kHz en GPIO21/22. Lecturas single-shot a 128 SPS: AIN0-1 con ±0.256 V y AIN2-3 con ±2.048 V. No pregunta al ADS1115 hasta que pasó el tiempo de una conversión |
| `src/esp32/hart_phy_esp32.*` | `HartPhy` | ADC continuo de IDF y `FskRx` en el core 1; GPTimer + ISR en IRAM → `FskTx` → DAC1 |
| `src/esp32/worker_freertos.*` | `Worker` | la prueba de lazo y el ajuste 4-20 mA a pasos: tarea de FreeRTOS + 2 semáforos |
| `src/esp32/web_esp32.*` | — | WiFi en modo punto de acceso + `WebServer` → `app::Api::handle()` (la misma que sirve la placa virtual) |
| `src/esp32/firmware_esp32.*` | — | arma todo; tareas y núcleos; comando `esp` |
| `src/hart/adc_type1.*`, `src/hart/ads1115.*` | — | lo **portable** de los drivers, con prueba en PC (`tests/test_drivers.cpp`, 28 verificaciones) |
| `src/app/core_selftest.*` | — | autoprueba del núcleo en memoria; la corren el ESP32 al arrancar y `tests/sketch_check` |

## 2. Tareas y núcleos

```
 core 1                                          core 0
 ┌──────────────────────────────────┐            ┌──────────────────────────────────────┐
 │ hart_rx (prioridad 21):          │──bytes──►  │ app (prioridad 2, cada 1 ms):         │◄─ Serial
 │  adc_continuous_read (bloques de │  (cola de  │  App::tick(): CLI, HartMaster,        │
 │  128 muestras) -> adc_type1 ->   │   256)     │  medición, LoopPower, WriteService,   │
 │  AdcRateMeter -> FskRx           │            │  FixedCurrentWatchdog                 │
 └──────────────────────────────────┘            │  WebServer -> app::Api                │◄─ WiFi
 ┌──────────────────────────────────┐            ├──────────────────────────────────────┤
 │ ISR del GPTimer (IRAM),          │◄─ send ──  │ trabajador (solo en prueba de lazo y  │
 │ 38 461.5 Hz: FskTx -> DAC1       │            │ ajuste; a turnos con la tarea app)    │
 └──────────────────────────────────┘            │ WiFi (pila de IDF)                    │
                                                 └──────────────────────────────────────┘
```

Arranque (`setup()` corre en la loopTask, core 1):

1. GPIO19 y GPIO33 en bajo.
2. Serial.
3. Se piden al heap la App y sus bitácoras (≈ 60 KB) y el búfer de la API (24 KB).
4. `HartPhyEsp32::begin()`: DAC al centro y GPTimer. Después el ADC continuo y la tarea `hart_rx`;
   el **primer segundo solo se mide la tasa real**. Así la ISR y la RX quedan en el core 1.
5. Se crea la tarea `app` en el core 0. Ahí arrancan, en orden:
   - NVS;
   - el ADS1115 (I2C desde el core 0);
   - la autoprueba del núcleo;
   - la App;
   - el WiFi.
6. La loopTask se borra.

## 3. Memoria y flash (arduino-cli, core esp32 3.3.13, partición por defecto)

| | Usado | Límite | |
|---|---|---|---|
| Programa (flash) | 1 198 749 B | 1 310 720 B | 91 % (casi todo es la pila de WiFi y el servidor web de IDF) |
| Variables globales | 52 808 B | 327 680 B | 16 % |
| Heap al arrancar | ≈ 275 KB | | menos ≈ 85 KB de la App y la API, y lo del WiFi |

- **Estáticos.** Los objetos que toca la ISR (la PHY: `FskTx` y su búfer) son estáticos, en DRAM
  interna. Todo lo demás se pide al heap una sola vez al arrancar (§9: nada de `new` en caminos de
  tiempo real).
- **Captura (`cap`).** `cap 1` pide unos 77 KB que se devuelven al terminar. Si no hay un bloque
  libre de ese tamaño, lo dice y sugiere `cap 1`.
- **Si el programa crece de más:** en el Arduino IDE, *Herramientas → Partition Scheme →
  Minimal SPIFFS (1.9 MB APP with OTA)*; con arduino-cli,
  `--fqbn esp32:esp32:esp32:PartitionScheme=min_spiffs`. No usamos SPIFFS: la página va
  dentro del programa (`ui_page.h`).

## 4. Revisión punto por punto

### CLAUDE.md §2 (seguridad)

| Regla | Cómo queda en el ESP32 |
|---|---|
| 2.1 Toda escritura por `check_write()` + `WriteSession` | No cambia: es `app::WriteService` (S5). Los adaptadores no arman tramas: `HartPhyEsp32::send()` solo transmite lo que le da `HartMaster`, y este solo acepta escrituras por `request_write_()`, privada de `WriteService` |
| 2.2 Candados | Iguales que en la placa virtual. El DIP ESCRITURA es GPIO18 con `INPUT_PULLUP` + R21 y el antirrebote de la App |
| 2.3 Corriente fija con el vigilante | `FixedCurrentWatchdog` en la tarea app. La salida al cerrar la página llega por `navigator.sendBeacon` → `WebServer` (cuerpo `text/plain` = argumento `plain`) → `/api/write/salir` |
| 2.4 K1 solo por `LoopPower`; abierto al arrancar, en error, sin medición | `safe_outputs_now()` es lo primero de `setup()`: `digitalWrite(LOW)` antes de `pinMode(OUTPUT)`, así el pin nunca sube. Si falta memoria para la App, `setup()` termina con K1 abierto. Sin ADS1115, `start()`/`fetch()` fallan y `LoopPower` no cierra K1. Durante el reset del chip GPIO19 queda en alta impedancia y R19 (10 kΩ a GND en la base de Q3) mantiene K1 abierto. `BoardEsp32::set_relay()` solo lo llama la App a través de `LoopPower` |
| 2.5 TX_EN en bajo salvo durante una trama | En bajo al arrancar (`safe_outputs_now()`) y antes de cualquier otra cosa en `HartPhyEsp32::begin()`. Lo sube solo `tx_begin_()`. Lo baja la ISR al terminar (`gpio_ll_set_level`, apto para ISR) y `abort_tx()` de inmediato. Además R11 (100 kΩ a GND). La ISR nunca lo sube, así que una `abort_tx()` en el core 0 contra la ISR en el core 1 no lo puede dejar en alto |
| 2.6 Escuchar antes de hablar; maestro secundario | No cambia: lo hace `HartMaster` antes de llamar a `send()`. La portadora viene de `FskRx` en el core 1 (`std::atomic`) |
| 2.7 La escucha jamás transmite | No cambia (`HartMaster::listen_only()`; `ModemTools` también la respeta). La PHY no transmite por su cuenta |
| 2.8 Aviso de áreas clasificadas | En la página (franja amarilla) y al arrancar por el monitor serie |

### CLAUDE.md §6 (ESP32)

| Punto | Cómo queda |
|---|---|
| 6.1 Arduino-ESP32 3.x | Core 3.3.13 (ESP-IDF 5.5), el mismo del CI |
| 6.2 ADC continuo de IDF, no `analogContinuous()` | `adc_continuous_new_handle/config/start/read`. GPIO34 → `adc_continuous_io_to_channel` = ADC1_CH6; formato `TYPE1`, `ADC_ATTEN_DB_12`, 12 bits, 38 400 Hz. La tasa **real** se mide con `hart::AdcRateMeter` (ventana de 1 s) y va a `FskRx::Config::fs_in_hz`. Hasta tenerla, el demodulador no recibe muestras: sin configurar no se le pueden dar (lo encontró `test_drivers.cpp`). Una tasa fuera de ±10 % del nominal se reporta y no se demodula. `fs` la muestra y avisa si se sale de ±2 % |
| 6.3 GPTimer + ISR en IRAM, sin float ni printf; `dac_ll_update_output_value()`; no `dac_continuous` | `on_alarm_` es `IRAM_ATTR` y solo usa enteros. Llama a `FskTx::next()` (`HART_IRAM`), una tabla de seno en `DRAM_ATTR` para `tone`, `dac_ll_update_output_value()` y `gpio_ll_set_level()`. `dac_oneshot` se usa solo para encender el canal y preparar GPIO25. 38 400 Hz exactos no salen de 80 MHz: el timer va a 10 MHz / 260 = 38 461.5 Hz y `FskTx` se configura con esa tasa, así 1200/2200 Hz y 1200 bps quedan exactos (sus acumuladores de fase y de bit lo permiten) |
| 6.4 Secuencia de TX | `send()`: la trama se arma con el timer parado. Después DAC al centro → `TX_EN = 1` → arranca el timer; la ISR da 38 muestras (≈ 1 ms) de centro y luego la trama. Al terminar, la ISR deja el DAC al centro, baja `TX_EN` y para el timer; `tx_busy()` pasa a false (la "notificación": `HartMaster` la ve en su `tick()`) |
| 6.5 I2C a 100 kHz en GPIO21/22 desde el core 0; 128 SPS single-shot alternando | `Wire.begin(21, 22, 100000)` en la tarea app (core 0). `app::Meas` alterna los canales y `MeasAds1115` espera 1/128 s + 10 % antes de leer |
| 6.6 GPIO19 en bajo desde el primer instante; GPIO18 con `INPUT_PULLUP` | Ver 2.4; `BoardEsp32::begin()` |
| 6.7 `rx_task` en el core 1 con prioridad alta; WiFi, web y medición en el core 0 | `hart_rx` en el core 1 con prioridad `configMAX_PRIORITIES − 4`. La tarea app (App + web + medición) en el core 0; el WiFi de IDF también va en el core 0 (`CONFIG_ESP32_WIFI_TASK_PINNED_TO_CORE_0`). La tarea app cede 1 ms por vuelta: el IDLE del core 0 alimenta el vigilante de tareas (`CONFIG_ESP_TASK_WDT_CHECK_IDLE_TASK_CPU0`) |

### Lo que encontró la compilación real

**`cli()` es una macro de Arduino-ESP32.** El core define `#define cli() portDISABLE_INTERRUPTS()`,
que se expande a `do { … } while (0)`. Rompía el método `App::cli()`:

- Ahora se llama `App::commands()`.
- `tests/arduino_stub/Arduino.h` define ahora esas macros con la **misma forma** que el core
  (`cli`, `sei`, `interrupts`, `noInterrupts`, `word`, `bit*`, `_min`/`_max`, `log_*`).
- Antes de cambiar el nombre, `make test` (`app_macro_check`) fallaba igual que el ESP32.

**`.bss` no cabía en DRAM.** Con todo estático sobraban 6 KB; por eso la App y la API van al heap
al arrancar (§3).

**El ISR del GPTimer no es IRAM-safe en este core** (`CONFIG_GPTIMER_ISR_IRAM_SAFE` apagado).
Mientras se escribe la flash (NVS), la ISR espera y una trama quedaría cortada. Por eso
`KvNvs` espera a que termine la trama antes de guardar.

## 5. Lo que solo el banco puede comprobar (H1, sin la placa)

Con el DevKit solo, conectado por USB, y el monitor serie a 115 200:

1. **Al arrancar:**
   - `Resultado: OK, la trama se decodifico` y el tiempo del DSP (< 10 µs por muestra; el
     presupuesto es 26);
   - `[hart] ADC continuo en GPIO34: ... Hz medidos` dentro de ±2 % de 38 400;
   - el aviso de que no hay ADS1115 (correcto sin la placa);
   - la dirección del WiFi.
2. **`esp`:** memoria, pila libre de la tarea app (debe quedar > 2 KB), ADC sin desbordes y sin
   palabras de otro canal, TX listo.
3. **Página:** el teléfono en el WiFi `HART-DIY`, `http://192.168.4.1`. La medición marca "sin
   med." y ALIMENTAR se niega: correcto.
4. **El módem completo en el chip:** un **cable de GPIO25 a GPIO34** (el DAC al ADC, sin la placa).
   - `tone 1200 1000` y `cap 1`, luego `python tools/analyze_capture.py captura.txt --plot cap.png`.
     Si el tono sale "dentado" de dos en dos, pon `HART_ADC_SWAP_PAIRS 1` en `config.h`.
   - `selftest 100`: 100/100 ecos.
5. **Cambia la clave del WiFi** (`set wifi_clave ...`) y reinicia.

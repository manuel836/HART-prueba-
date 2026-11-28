# CLAUDE.md — Comunicador HART DIY v2 "todo en uno" (ESP32 + módem HART por software)

Este archivo es el contexto permanente del proyecto para Claude Code. Léelo completo
antes de tocar código. Idioma de trabajo: **español** (comentarios y mensajes en
español; identificadores en inglés).

## 0. Modo de trabajo: SIMULACIÓN PRIMERO

El usuario **todavía no tiene ninguna pieza** (ni ESP32, ni placa, ni transmisor).
Mientras no diga lo contrario se trabaja en la **Ruta A** de `docs/PLAN.md`:

- Todo se desarrolla y se acepta contra la **placa virtual** (`sim/`, diseño en
  `docs/simulacion.md`) y en el CI. No pidas conectar nada, ni puertos COM, ni subir
  firmware; `arduino-cli` se usa solo para **compilar**.
- Cada función nueva: primero portable (`src/app/`, `src/hart/`) con su prueba en PC y su
  guion de escenario en `sim/pruebas/`; el código del ESP32 son adaptadores delgados de
  las interfaces de `src/hal/`.
- La placa virtual reproduce el hardware de `hardware/` (valores de
  `hardware/sim/resultados.txt`). Si cambias el modelo, justifica con esos datos.
- Cuando el usuario diga que ya tiene los materiales, se pasa a la **Ruta B**
  (`docs/guia_fisica.md` y fases H de `docs/PLAN.md`).

## 1. Qué es

Un comunicador HART de bolsillo hecho en casa, en **una sola placa de baquelita**:

- El **ESP32 DevKit V1 (WROOM-32, 30 pines)** va en zócalo y hace de módem por
  software: muestrea el lazo con el ADC a 38.4 kHz y demodula Bell 202 FSK (1200 bps,
  1200 Hz = '1', 2200 Hz = '0', 8 datos + paridad impar + 1 stop); para transmitir
  genera el seno FSK con su DAC.
- **Front-end HART** (hoja 1 del esquemático): aislamiento en DC, receptor pasa-banda,
  filtro y switch de transmisión.
- **Alimentación de lazo** (hoja 2): power bank → USB del ESP32 → 5 V → elevador MT3608
  a 24 V → multiplicador de capacitancia + limitador (~31 mA) → relevador K1 → bornes.
  Resistencia HART de 250 Ω integrada: R22 240 Ω del lado LAZO+ (entre K1 y el borne)
  + shunt de 10 Ω del lado LAZO−; así el receptor ve la señal completa también cuando
  la placa alimenta. Entrada para fuente externa (OR de diodos).
- **Medición** con ADS1115: mA del lazo (shunt de 10 Ω) y voltaje en bornes
  (divisores de 4.7 MΩ). Sirve para el enclavamiento y para el ajuste 4-20 mA.
- Quien mantiene el proyecto es **técnico instrumentista**: domina lazos 4-20 mA,
  transmisores, DCS/PLC. Programa ESP32 en el **Arduino IDE**. No le expliques qué es
  un lazo.
- Repositorio en GitHub (`manuel836/HART-prueba-`, licencia MIT). Trabaja en
  una rama y abre *pull request* hacia `main`; el CI (`.github/workflows/ci.yml`) corre
  `make test` y compila el sketch para ESP32 con arduino-cli.

Modos de conexión (ver docs/hardware.md):

| Modo | K1 | Para qué |
|---|---|---|
| LAZO | abierto (reposo) | en paralelo con un lazo vivo que ya tiene fuente y resistencia (DCS/PLC) |
| ALIMENTAR | cerrado | banco: la placa da 24 V y la resistencia de 250 Ω (power bank o FUENTE EXT) |
| 4 HILOS | abierto + JP2 | transmisor con salida activa: mA+ → LAZO+, mA− → COM (J3−) |

Objetivo: leer y, cuando el usuario lo necesite, **escribir** (con candados) en
transmisores HART 5/6/7 desde el **teléfono** (WiFi + página web servida por el ESP32)
y por USB/serial; además medir mA y hacer prueba de lazo y ajuste 4-20 mA.

## 2. Reglas de seguridad (NO negociables)

1. **Toda escritura HART pasa por `hart::check_write()` y `hart::WriteSession`**
   (`src/hart/hart_write_guard.h`). No existe otro camino para mandar un comando de
   escritura: ni la CLI, ni la web, ni un comando "raw". Si un comando no es de lectura
   conocida (lista blanca `is_read_command()`), se trata como escritura
   (`is_write_command()` es exactamente lo contrario).
2. Candados de escritura (todos): `HART_ALLOW_WRITES = 1`, DIP **ESCRITURA** en ON
   (GPIO18 en bajo), equipo identificado en esta sesión (cmd 0 + cmd 15) y no
   protegido, confirmación en 2 pasos (prepare → token → commit en < 30 s, mismo
   equipo), modo experto para cmd 6, 42 y toda escritura que el firmware no sabe armar
   (específicos 128–253, 254/255 y cualquier comando desconocido). En modo **LAZO**
   (lazo vivo), los comandos que cambian la medición o la corriente exigen que el
   usuario confirme "lazo en manual / bypass autorizado".
3. **Corriente fija (cmd 40)**: siempre con `FixedCurrentWatchdog`; al salir de la
   pantalla, al perder la conexión web, en error o tras `HART_FIXED_CURRENT_IDLE_MS`,
   mandar cmd 40 con 0 mA. El ajuste 4-20 mA usa `run_current_trim()`, que ya sale
   de corriente fija en todos los caminos.
4. **Relevador K1 (24 V en bornes)**: solo a través de `hart::LoopPower`. Nunca cerrar
   K1 si hay más de `LOOP_LIVE_V` en bornes con K1 abierto (lazo vivo), si ya circula
   corriente por el shunt con K1 abierto (transmisor de 4 hilos con JP2), ni si no hay
   medición (ADS1115). Al arrancar, en reset, en error o al perder la medición: K1
   abierto (GPIO19 en bajo). El DIP **ARMAR 24V** corta la base de Q3 por hardware.
5. `TX_EN` (GPIO33) siempre en BAJO salvo mientras se transmite una trama. Al arrancar,
   en error o en `abort`, ponlo en bajo de inmediato.
6. **Escuchar antes de hablar**: antes de transmitir, el lazo debe estar sin portadora
   al menos `HART_IDLE_BEFORE_TX_MS`. Por defecto somos **maestro secundario** (bit 7
   de la dirección = 0). El cmd 38 solo lo manda un maestro primario.
7. El modo **sniffer/escucha** jamás transmite.
8. La placa no está certificada: la interfaz y la documentación deben recordar que no
   se usa en áreas clasificadas ni del lado de campo de barreras IS.

## 3. Hardware v2 (fijo; no cambies pines sin actualizar `hardware/`)

| Señal | ESP32 | Notas |
|---|---|---|
| ADC_RX | GPIO34 (ADC1_CH6) | solo entrada. Señal centrada en VREF ≈ 1.32 V |
| DAC_TX | GPIO25 (DAC1) | seno FSK centrado en `HART_DAC_CENTER` |
| TX_EN | GPIO33 | alto = switch U2A cerrado (TX). Pull-down R11 100k. **(v1 usaba GPIO27)** |
| SCL / SDA | GPIO22 / GPIO21 | ADS1115 en 0x48 (pull-ups en el módulo) |
| RELE | GPIO19 | alto = Q3 energiza K1 (si DIP ARMAR 24V en ON) |
| ESCRITURA | GPIO18 | entrada; BAJO = DIP ESCRITURA en ON (pull-up R21 10k) |
| LED | GPIO2 | LED azul de la DevKit (portadora / actividad) |
| 5V | VIN | viene del power bank por el USB del ESP32; alimenta el MT3608 y la bobina de K1 |
| 3V3 | 3V3 | front-end (U1 vía R14 = 3V3A, U2) y ADS1115 |

ADS1115 (`config.h`): AIN0−AIN1 = shunt de 10 Ω (PGA ±0.256 V → 0.78 µA/cuenta);
AIN2 = divisor de **LAZO−**, AIN3 = divisor de **LAZO+** → `V_bornes = −(AIN2−AIN3)·48`
(PGA ±2.048 V). Usar `hart::shunt_counts_to_ma()` / `terminal_counts_to_v()` y
calibración de 2 puntos (`two_point_cal`) guardada en NVS.

Datos verificados:

- Front-end (`tools/afe_mna.py`): receptor 480 Hz–4 kHz, ganancia ≈ 2.66 → **cuentas
  pico ≈ 1.65 × mVpp en el lazo**; umbrales de portadora ON 165 / OFF 140 cuentas.
  TX: `HART_DAC_AMPLITUDE = 46` ≈ 0.41–0.45 Vpp sobre 250 Ω y ≈ 0.5 Vpp en ALIMENTAR.
- Ruta HART completa (`hardware/sim/sim_hart_ac.py`, ngspice, front-end + etapa + carga):
  carga vista por el transmisor 247 Ω (LAZO con 250 Ω), 290 Ω (ALIMENTAR), 247 Ω
  (4 HILOS); RX en el ADC por cada 1 mApp: 655 / 750 / 659 mVpp.
- Etapa de 24 V (`hardware/sim/sim_etapa24v.py`, ngspice): 15.9 V en bornes a 20 mA
  (14.0 V con un TIP31C de β bajo); límite en corto ≈ 31 mA; 0.4–0.9 W en Q1;
  rechazo del rizo del elevador −56 dB a 1.2 kHz; impedancia del lazo 295 Ω.
- ADC del ESP32 con atenuación **12 dB**: ~0.15–2.45 V lineal.

## 4. Estructura del repositorio

```
CLAUDE.md                  este archivo
README.md                  resumen para humanos
docs/PLAN.md               fases, tareas y criterios de aceptación  <- guía de trabajo
docs/PROMPTS.md            prompts listos para pegar (por fase y de depuración)
docs/hardware.md           armado, modos de conexión, puesta en marcha, calibración
docs/protocolo_hart.md     tramas, comandos de lectura y ESCRITURA, tablas
docs/seguridad.md          reglas de uso en planta
docs/simulacion.md         la placa virtual: interfaces, modelos, escenarios, pruebas
docs/guia_fisica.md        compras y orden de armado (Ruta B)
firmware/hart_diy/         sketch de Arduino (abrir hart_diy.ino en Arduino IDE)
  config.h                 pines y constantes (fuente única)
  hart_diy.ino             (S6) arma la misma App que sim/ sobre src/esp32/ (en la PC: solo la autoprueba)
  src/hal/                 (S1) interfaces de hardware: HartPhy, MeasIO, BoardIO, Clock, KvStore, Console,
                           Worker (S5b: corre run_current_trim/run_loop_check a pasos con la App)
  src/app/                 (S1–S5) aplicación portable: HartMaster, Cli, Api, página web, Settings, App,
                           WriteService (S5: el único camino de escritura; usa check_write + WriteSession;
                           write_ops.cpp: corriente fija con el vigilante, prueba de lazo, ajuste, experto)
  src/esp32/               (S6) adaptadores del ESP32 (solo arduino-cli): board, kv_nvs, meas_ads1115,
                           hart_phy_esp32 (ADC continuo core 1, GPTimer+ISR IRAM -> DAC), worker_freertos,
                           web_esp32, firmware_esp32 (tareas y núcleos; comando 'esp'); docs/firmware_esp32.md
  src/hart/                NÚCLEO PORTABLE Y VERIFICADO (no depende de Arduino)
    hart_fsk_tx.* / hart_fsk_rx.*   módem FSK (TX entero apto para ISR / RX correladores)
    hart_link.*            tramas: armado, parser, direcciones
    hart_app.*             comandos de lectura 0,1,2,3,12,13,14,15,20; tablas
    hart_describe.*        texto legible de una trama (CLI / sniffer)
    hart_write.*           lectura/escritura (lista blanca), peticiones de ESCRITURA
                           (6,17,18,19,22,34-47,49,59), eco, códigos
    hart_write_guard.*     candados, sesión de 2 pasos, vigilante de corriente fija
    hart_trim.*            ajuste asistido 4-20 mA (40/45/46) y prueba de lazo
    loop_power.*           modos LAZO/ALIMENTAR con enclavamiento; escalas del ADS1115
    adc_type1.* / ads1115.*  (S6) lo portable de los drivers: bloques TYPE1 del DMA, tasa real, registros
tests/                     pruebas en PC (make test): 150 del núcleo + app_tests + master_tests + api_tests + drv_tests
                           (S6: test_drivers.cpp) + sketch_check + app_macro_check
  fakes_hal.h, fake_bus.h  dobles de src/hal/ y PHY HART falsa (los comparten las pruebas de la app)
  thread_worker.h          hal::Worker en la PC (hilo a turnos; también lo usa sim/)
  sim_channel.h            canal simulado: lazo + front-end + ADC del ESP32
  sim_device.h             incluye sim/devices/sim_device.h (transmisor HART simulado)
  arduino_stub/            Arduino.h falso con las macros del core: compila el sketch en PC
sim/                       placa virtual (sim/LEEME.md): placa_virtual (CLI; --web PUERTO), modelo_placa,
                           canal_hart (bus HART en modo bytes, equipos, DCS), phy_analogica (FSK,
                           ruido, front-end y ADC; usa tests/sim_channel.h), devices/sim_device.h,
                           escenarios/*.json, pruebas/*.txt (guiones); make -C sim test / web-test
                           (test incluye persistencia: ajustes entre dos procesos con el mismo --kv)
                           servidor_web.* + third_party/cpp-httplib (MIT): la página y la API en la PC
                           placa.h (Firmware + Placa: la comparten placa_virtual y la demo)
                           wasm/ (S7): demo.cpp (Emscripten, Worker en fibra), demo.js (fetch -> API),
                           prueba_demo.mjs (Node) y prueba_navegador.mjs (WebKit/Chromium tamaño iPhone);
                           make -C sim wasm / wasm-test -> sim/build/demo (GitHub Pages)
web/index.html             (S3) LA página (HTML+CSS+JS, sin CDNs, < 80 KB) -> tools/gen_ui_page.py ->
                           src/app/ui_page.h (no editar a mano); S7: la misma página + demo.js (gen_demo.py)
tools/                     decodificador de capturas, DSP de referencia en Python, AFE, gen_ui_page.py,
                           capturas_web.js (capturas de la página con Chromium sin pantalla),
                           gen_demo.py (S7: arma la carpeta de la demo para GitHub Pages)
hardware/                  planos_hart_diy_v2.pdf, láminas SVG/PNG, BOM, pcb_ruteada.json
  scripts/netlist.py       FUENTE ÚNICA del circuito (PCB, BOM y verificaciones)
  scripts/                 gen_schematic, sa_place (colocación), gen_pcb (ruteo) + export_pcb,
                           render_pcb, gen_wiring, gen_bom, gen_planos_pdf
  sim/                     ngspice: etapa de 24 V (sim_etapa24v.py) y ruta HART completa
                           (sim_hart_ac.py); resultados.txt
```

## 5. Arquitectura del firmware (objetivo)

```
 core 1 (tiempo real)                         core 0 (red / UI)
 ┌──────────────────────────────┐            ┌──────────────────────────────┐
 │ rx_task: adc_continuous_read │──bytes──►  │ hart_master (transacciones)  │◄─ CLI serial
 │  → FskRx.push() → FrameParser│──tramas──► │  WriteSession + check_write  │◄─ web/API (WiFi AP)
 └──────────────────────────────┘            │ meas_task: ADS1115 cada 100ms│
 ┌──────────────────────────────┐            │  → LoopPower.poll()          │
 │ GPTimer ISR 38.4 kHz (IRAM): │◄─ start ── │ FixedCurrentWatchdog         │
 │  dac = FskTx.next()          │            └──────────────────────────────┘
 └──────────────────────────────┘
```

- **No reescribas el DSP** de `src/hart/` ni la lógica de candados: están verificados.
  Si necesitas cambiarlos: primero una prueba en `tests/` que falle, luego el cambio,
  luego `make test`.
- `src/hart/` no incluye `Arduino.h` ni nada del ESP32 (salvo `hart_port.h`). Lo
  específico del ESP32 va en archivos nuevos del sketch (`hart_phy_esp32.*`,
  `hart_master.*`, `meas_ads1115.*`, `web_ui.*`). Las piezas portables nuevas van en
  `src/hart/` con interfaz abstracta y prueba en PC.
- **No uses como identificador ningún nombre que Arduino-ESP32 define como macro**
  (`OUTPUT`, `INPUT`, `HIGH`, `LOW`, `DISABLED`, `DEFAULT`, `CHANGE`, `B0`/`B1`…, `F(`):
  rompe la compilación en el ESP32. `make test` compila el sketch completo contra
  `tests/arduino_stub/Arduino.h`, que define esas macros (por eso existe
  `WriteRisk::FORCES_OUTPUT` y no `OUTPUT`).

## 6. Detalles críticos del ESP32

1. **Toolchain**: Arduino-ESP32 **3.x** (ESP-IDF 5.1+).
   `arduino-cli compile --fqbn esp32:esp32:esp32 firmware/hart_diy` y
   `arduino-cli upload -p COMx --fqbn esp32:esp32:esp32 firmware/hart_diy`.
2. **ADC continuo (RX)**: API de IDF `esp_adc/adc_continuous.h` directamente. **No**
   `analogContinuous()` de Arduino (entrega promedios). Solo ADC1, I2S0, formato TYPE1,
   mínimo 20 kHz (usamos 38 400). **Mide la tasa real** al arrancar y pásala a
   `FskRx::Config::fs_in_hz` (tolera ±2 %). Atenuación `ADC_ATTEN_DB_12`.
3. **DAC (TX)**: GPTimer a 38 400 Hz con ISR en IRAM; sin float ni printf en la ISR;
   escribir con una ruta apta para ISR (`dac_ll_update_output_value()`). No uses
   `dac_continuous` (comparte el I2S0 con el ADC continuo).
4. Secuencia de TX: DAC al centro → `TX_EN=1` → ~1 ms → `tx.start()` + timer → al
   terminar: timer parado, DAC al centro, `TX_EN=0` → notificación a la tarea.
5. **I2C** (Wire) a 100 kHz en GPIO21/22 desde el core 0. El ADS1115 tarda 1/SPS por
   conversión: usar 128 SPS en modo single-shot alternando AIN0-1 y AIN2-3.
6. **GPIO19 (relevador)** debe quedar en bajo desde el primer instante del `setup()`.
   **GPIO18** con `INPUT_PULLUP` (además de R21).
7. Tareas: `rx_task` en el **core 1**, prioridad alta; WiFi/web/medición en el core 0.

## 7. Protocolo HART: lo esencial (detalle en docs/protocolo_hart.md)

- Trama: `FF×N` + delimitador + dirección (1 o 5 bytes) + comando + byte count + datos
  + checksum XOR. Delimitador 0x02/0x82 = STX, 0x06/0x86 = ACK, 0x01/0x81 = BACK.
- Respuesta: 2 bytes de estado antes de los datos (código de respuesta; estado del
  equipo). En ERROR el equipo no manda datos.
- Escritura: `req_*()` arma la petición; `classify_rc()` dice OK / AVISO (8, 14) /
  ERROR / OCUPADO (32-34) / ERROR DE COMUNICACIÓN; `echo_matches()` verifica el eco;
  después de escribir, **releer** (cmd 13/15/...) y mostrar antes/después.
- Tiempos: STO 256.7 ms; RT1 secundario 375.8 ms; timeout 400 ms, 2 reintentos.
- Para cruzar resultados: el paquete de Python `hart-protocol` (PyPI).

## 8. Cómo trabajar (flujo)

1. Antes de cambiar el núcleo: `cd tests && make test` (deben salir 150 OK y el
   `sketch_check` debe decodificar la trama de prueba). Cuando exista `sim/`:
   `make -C sim test` (guiones de escenario) también en verde.
2. Problemas de señal: comando `cap <segundos>` → `#CAPTURE fs=<Hz medida> n=<N>` +
   cuentas crudas + `#END`; analizar con `tools/hart_decode` o
   `python tools/analyze_capture.py captura.txt --plot cap.png` (921 600 baudios).
3. Ruta A: solo compila con arduino-cli. Ruta B: compila, sube y monitor serie a 115 200.
4. Trabaja por fases (docs/PLAN.md). Al terminar cada fase: resumen, evidencia y lo que falta.
5. Commits pequeños con mensaje en español.

## 9. Convenciones de código

- C++17, sin excepciones ni RTTI, sin `new` en caminos de tiempo real.
- Todo decodificador o comando nuevo lleva prueba en `tests/` con un vector conocido.
- Nada de `delay()` en tareas de tiempo real; usa notificaciones/colas de FreeRTOS.
- Mensajes de error accionables (los textos de `guard_text()`, `write_rc_text()` y
  `loop_event_text()` ya lo son: muéstralos tal cual).

## 10. Pregunta al usuario antes de

- Cambiar pines, valores de la placa o el orden de bornes.
- Relajar cualquier candado de escritura o del relevador, o agregar comandos de
  escritura nuevos (incluidos específicos del fabricante).
- Escribir en un transmisor real por primera vez (que te diga marca/modelo y que esté en banco).
- Instalar herramientas grandes en su PC (dile qué y por qué), o usar otro puerto COM.
- Pasar de la Ruta A a la Ruta B (que confirme que ya tiene los materiales).

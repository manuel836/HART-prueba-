# Plan de trabajo (v2 "todo en uno"): simulación primero, hardware después

Dos rutas:

- **Ruta A: simulación (sin ninguna pieza).** Todo el firmware se desarrolla y se
  prueba en la PC contra la placa virtual de [`docs/simulacion.md`](simulacion.md). Se
  puede hacer completa con Claude Code en la web, desde el teléfono.
- **Ruta B: hardware (cuando ya tengas los materiales).** Fabricar, armar y verificar
  en físico lo que la simulación no puede comprobar. Guía de compras y armado:
  [`docs/guia_fisica.md`](guia_fisica.md).

Reglas para todas las fases: cada fase en su rama con *pull request* hacia `main`; el CI
en verde; evidencia al terminar (salida de pruebas o guiones, capturas de la web) y un
resumen corto. No se avanza de fase si los criterios de aceptación no se cumplen.

---

# Ruta A: simulación

## S0 — Punto de partida (sin hardware)

1. Revisar el entorno: g++/make, Python 3 (`numpy scipy matplotlib`) y `arduino-cli` con
   el core `esp32:esp32` 3.x **solo para compilar** (no hay ESP32 que programar).
2. `make -C tests test` → 150 verificaciones OK y `sketch_check` decodifica la trama.
3. `arduino-cli compile --fqbn esp32:esp32:esp32 firmware/hart_diy` sin errores.

**Aceptación**: pruebas OK, compilación OK, CI en verde.

## S1 — Interfaces de hardware y placa virtual: medición, relevador e interruptores

1. Crear `src/hal/` (`HartPhy`, `MeasIO`, `BoardIO`, `Clock`, `KvStore`, `Console`).
2. `src/app/`: `LoopPowerIO` sobre `BoardIO` + `MeasIO` (relevador, ADS1115 con
   `shunt_counts_to_ma()` / `terminal_counts_to_v()`, promedio de 4 lecturas, signo del
   voltaje: AIN2 = LAZO−, AIN3 = LAZO+), `LoopPower::poll()` cada 100 ms, DIP ESCRITURA
   con antirrebote, apagado automático tras `LOOP_AUTO_OFF_MIN`.
3. `sim/`: placa virtual con reloj, interruptores y puentes, modelo eléctrico del lazo y
   ADS1115 con errores (ver `simulacion.md` §3.1); `sim/placa_virtual` con CLI: `meas`,
   `power on|off`, `cal ma|v`, `help` y los comandos `sim ...`.
4. `make -C sim test` con guiones de escenario; agregarlo al CI.

**Aceptación** (guion `sim/pruebas/s1_enclavamientos.txt`; gemelo de H3):
- `sin_nada`: `power on` → "no circula corriente"; ≈ 22–23 V en bornes.
- `banco_hart7`: 4 / 12 / 20 mA → 21.3 / 18.6 / 15.9 V ± 0.3 V; mA ± 0.01 mA tras `cal ma`.
- `lazo_vivo`: `power on` se niega ("hay voltaje en bornes") y K1 no cierra.
- `cuatro_hilos`: `meas` muestra la corriente y `power on` se niega ("ya circula corriente").
- `fallas` → corto: sobrecorriente y K1 abierto en < 1 s; ADS1115 caído: no alimenta.
- `sim dip armar off`: `power on` → "no apareció voltaje" y K1 abierto.

## S2 — Canal HART virtual y maestro HART

1. `HartPhy` virtual: modo bytes (tiempos reales) y modo analógico (`FskTx` → lazo con
   ruido y hum → modelo del receptor y del ADC → `FskRx`).
2. Transmisores simulados (multidrop, burst, HART 5/6/7, protegido, ocupado, sin
   respuesta) y un maestro primario de DCS que pregunta cada segundo.
3. `HartMaster` portable: escuchar antes de hablar, timeout 400 ms, 2 reintentos,
   preámbulos 10 hasta el cmd 0 y luego `max(5, cmd0.min_preambles_m2s)`, descarta el eco
   propio, transmite dentro de RT2 con un equipo en burst.
4. CLI: `scan [max]`, `info`, `pv`, `status` (cmd 48), `sniff on|off`, `stats`,
   `raw <hex>` (solo lecturas conocidas: `is_read_command()`), y para el modo analógico
   `fs`, `level`, `cap <s>`, `tone`, `selftest`.

**Aceptación** (gemelo de H3 y H4):
- `scan` encuentra el equipo en `banco_hart7` y los 3 de `multidrop`; `info` coincide con
  el escenario; `pv` coincide con los mA del lazo virtual (± 0.05 mA) y con el %.
- 1000 transacciones en modo bytes sin fallas; en `ruido_alto` (analógico) ≥ 99.5 % a la
  primera y 100 % con reintentos.
- `lazo_vivo`: `sniff` muestra las tramas del DCS; nuestras peticiones nunca se enciman.
- Sin respuesta, checksum malo, código 64 y equipo ocupado dan mensajes claros.
- `selftest` 100/100 en modo analógico; `cap 1` produce una captura que
  `tools/analyze_capture.py` decodifica.

## S3 — Interfaz web y API (en la PC y en el teléfono)

1. `Api` portable + página única en `web/` (sin CDNs, < 80 KB) → `src/app/ui_page.h`.
2. `placa_virtual --web 8080` con `cpp-httplib`.
3. Pantalla principal: selector de modo LAZO / ALIMENTAR con el estado real del relevador
   y los mensajes de `loop_event_text()`, mA y V en vivo, escanear, tarjeta del equipo,
   PV grande, barra 4-20 mA, estado decodificado, variables, gráfica de 2 min, escucha,
   aviso permanente de áreas clasificadas e indicador del DIP ESCRITURA.
4. API JSON: `GET /api/scan`, `/api/device?addr=`, `/api/pv?addr=`, `/api/meas`,
   `POST /api/power {on:bool}`, `/api/sniff`, `/api/stats`, `/api/export?addr=`.
5. Exportar a inventario (JSON y CSV): `tag, long_tag, descriptor, message, fecha,
   fabricante_id, fabricante, tipo_equipo, id_equipo, hart_rev, rev_equipo, rev_sw,
   rev_hw, lrv, urv, unidades, amortiguamiento_s, funcion_transferencia, alarma,
   proteccion_escritura, numero_serie_sensor, limites_sensor, ma_medido, v_bornes`.

**Aceptación** (gemelo de H4):
- En el navegador de la PC y en el teléfono (misma red WiFi): escanear, PV ≥ 2 veces/s,
  cambiar de modo con el enclavamiento visible, exportar JSON y CSV.
- Pruebas de la API en el CI; capturas de pantalla en el PR.

Hecho: `tests/test_api.cpp`, `sim/pruebas/s3_api.txt`, `make -C sim web-test` y las
capturas de `docs/img/s3_*.png`. La PV en vivo llega a ~2.1 veces/s; a 1200 bps el cmd 1
da como mucho ~2.3, así que el cmd 3 y el cmd 2 van cada 4 s y cada 8 s.

## S4 — Ajustes y calibración

1. `Settings` en `KvStore` (archivo JSON en la PC, NVS en el ESP32): amplitud de TX,
   centro del DAC, umbrales de portadora, maestro primario/secundario, contraseña WiFi,
   calibraciones de mA y V.
2. Calibración de 2 puntos contra el ADS1115 virtual con error; medidor de nivel de
   portadora en mVpp; bitácora descargable; barrido multidrop 0..63.

**Aceptación**: tras `cal ma` el error queda en ± 0.01 mA; los ajustes sobreviven a
reiniciar `placa_virtual`; el barrido encuentra los equipos de `multidrop`.

Hecho:
- **Calibración:** tras `cal ma` (por la CLI o por la página) la placa mide 4.000 / 12.001 /
  20.000 mA con el patrón en 4 / 12 / 20.
- **Persistencia:** los ajustes y la calibración sobreviven a `sim reiniciar` y a otro proceso con
  el mismo `--kv` (`make -C sim persistencia`).
- **Barrido:** 0..63 encuentra los 5 equipos de `multidrop_63` en 37 s.
- **Pruebas:** `tests/test_app.cpp`, `test_master.cpp`, `test_api.cpp` y `sim/pruebas/s4_ajustes.txt`.

## S5 — Escritura con candados, prueba de lazo y ajuste 4-20 mA

Integración de lo que ya está probado (`hart_write`, `hart_write_guard`, `hart_trim`).
**Nada sale al lazo sin `WriteSession::prepare()` → confirmación → `commit()`.**

1. `GuardContext` real: `compiled_in`, DIP ESCRITURA, identificación (cmd 0 + 15),
   `write_protect`, modo del lazo, `loop_ack` y `expert` desde la UI.
2. Flujo (CLI y web): formulario → `POST /api/write/prepare` (antes → después, riesgo y
   token) → confirmación (en modo LAZO con la casilla "lazo en manual / bypass") →
   `POST /api/write/commit {token}` → `classify_rc` + `echo_matches` → releer y mostrar
   antes/después → bitácora.
3. Pantallas: identificación (TAG, descriptor, fecha, mensaje, TAG largo, ensamble);
   rango (35, 36/37, 44, 34, 47); cero (43); **prueba de lazo** (`run_loop_check`) y
   **ajuste 4-20 mA** (`run_current_trim`) con la medición de la placa o tecleando la
   del multímetro; experto (6, 42, específicos en hexadecimal).
4. `FixedCurrentWatchdog`: botón "SALIR DE CORRIENTE FIJA" y salida automática al cerrar
   la página, perder la conexión o pasar el tiempo.

**Aceptación** (gemelo de H5):
- DIP ESCRITURA en OFF: ninguna escritura sale (no aparece en `sniff`); lo mismo sin
  identificar, con equipo protegido, token vencido o de otro equipo, y en `lazo_vivo`
  sin la casilla de bypass.
- TAG, descriptor, rango y amortiguamiento se escriben y se releen iguales.
- Ajuste 4-20 mA contra el DAC simulado con error: 4.000 y 20.000 mA ± 0.002 mA y el
  equipo fuera de corriente fija al terminar, también si se interrumpe a la mitad.

S5 va en dos partes:

- **S5a**: escritura de identificación y rango con todos los candados.
- **S5b**: prueba de lazo, ajuste 4-20 mA, corriente fija y modo experto.

Hecho en S5a:
- **Candados.** Con el DIP ESCRITURA en OFF, sin identificar, con el equipo protegido, con el
  código vencido, con el de otro equipo, si apagan el DIP entre preparar y confirmar, y en
  `lazo_vivo` sin bypass, no sale ninguna escritura. Lo comprueban:
  - el contador `escrituras 0` del transmisor simulado;
  - la escucha (`/api/sniff`);
  - `tests/test_api.cpp`, trama por trama.
- **Escritura y relectura.** TAG, descriptor, rango y amortiguamiento se escriben y se releen
  iguales; el mensaje y la fecha también.
- **Respuestas del equipo.** Se muestran como corresponde:
  - aviso 8 (ajustado): se muestra el valor que quedó;
  - error 10 (fuera de límites) y 16 (bloqueado);
  - ocupado;
  - sin respuesta (de todos modos intenta releer).
- **Pruebas:** `tests/test_api.cpp` (227), `sim/pruebas/s5_escritura.txt` (72) y la
  escritura por HTTP en `make -C sim web-test`.

Hecho en S5b:
- **Ajuste 4-20 mA.** Contra el DAC simulado con error (4.007 / 20.008 mA antes), con la placa
  calibrada: 4.000 y 20.000 mA ± 0.002 en el patrón. Con el multímetro tecleado en un lazo
  vivo (con bypass), igual.
- **Siempre sale de corriente fija.** El equipo sale al terminar y también si se interrumpe:
  con 'salir', con el DIP apagado a la mitad (no sale ningún cmd 45/46 más), al perder la
  página o porque nadie teclea la lectura en 5 min.
- **Corriente fija.** Sale con 'salir', al cerrar u ocultar la página, al perder la conexión,
  tras 5 min sin uso o si se corta la alimentación. Sale aunque hayan apagado el DIP, con la
  autorización de la entrada (lo decidió el usuario); esa autorización no sirve para nada más.
- **Modo experto.** Dirección de sondeo, reset y comandos crudos (específicos 128..253, con
  confirmación). Lo decidió el usuario.
- **Pruebas:**
  - `tests/test_api.cpp` (273, con el trabajador a pasos);
  - `sim/pruebas/s5b_corriente.txt` (63) y `s5b_ajuste.txt` (98);
  - la corriente fija por HTTP en `make -C sim web-test`.

## S6 — Drivers del ESP32 (compilados, sin placa)

1. `hart_phy_esp32` (ADC continuo de IDF en GPIO34 a 38 400 Hz, tarea en el core 1;
   GPTimer + ISR en IRAM → DAC1; secuencia de TX_EN de CLAUDE.md §6.4), `meas_ads1115`
   (Wire, 128 SPS single-shot), `board_esp32` (GPIO19 en bajo desde el primer instante,
   GPIO18 con pull-up, LED), `web_esp32` (WebServer → `Api`), `kv_nvs` (`Preferences`).
2. `hart_diy.ino` arma la misma `App` que la placa virtual.
3. Las partes portables de los drivers (lectura de los bloques DMA TYPE1, cálculo de la
   tasa real, registros del ADS1115) con prueba en PC.

**Aceptación**: el CI compila; reporte de flash y RAM de `arduino-cli` dentro de
límites; revisión punto por punto contra CLAUDE.md §2 y §6.

Hecho (detalle en `docs/firmware_esp32.md`):
- **Compila** con el core 3.3.13: 1 198 749 B de programa (91 %) y 52 808 B de variables
  globales (16 %). La App y la API van al heap al arrancar: estáticas no cabían en la DRAM.
- **Revisión punto por punto** contra §2 y §6 en `docs/firmware_esp32.md` §4. Encontró y
  corrigió tres cosas:
  - `App::cli()` chocaba con la macro `cli()` de Arduino-ESP32; ahora el stub de la PC tiene
    las macros con la misma forma y `app_macro_check` lo detecta;
  - la `.bss` no cabía en la DRAM;
  - escribir NVS en medio de una trama la cortaría: ahora espera a que termine.
- **Lo portable, con prueba en PC:** `tests/test_drivers.cpp` (28 verificaciones):
  - bloques TYPE1;
  - la tasa medida;
  - una trama de punta a punta con el reloj del ADC 1.5 % rápido;
  - los registros del ADS1115 (0x8583 del datasheet).
- **Al arrancar,** la autoprueba del núcleo corre en el propio ESP32 (la misma que
  `sketch_check`). El comando `esp` da el estado para H1.

## S7 — Demo en el navegador (opcional, recomendada)

Compilar `App` + placa virtual a WebAssembly (Emscripten) y publicarla con GitHub Pages
desde el CI. **Aceptación**: abre en Safari del iPhone, se elige el escenario y la
página es la misma que servirá el ESP32. (Requiere el repositorio público.)

Hecho (diseño en `docs/simulacion.md` §3.7): https://manuel836.github.io/HART-prueba-/
- **La misma página y la misma App:**
  - `tools/gen_demo.py` copia `web/index.html` sin cambios y solo le agrega `hart_demo.js`
    (Emscripten 6.0.13) y `sim/wasm/demo.js`;
  - `demo.js` cambia `fetch()` y `sendBeacon` de `/api/` por `app::Api::handle()` de la placa
    virtual (`sim/placa.h`, la misma de `placa_virtual`);
  - sin hilos (GitHub Pages no da COOP/COEP): la prueba de lazo y el ajuste corren en una
    fibra (ASYNCIFY).
- **Panel de la demo:** escenario (los 13; también `?escenario=`), DIP ESCRITURA, PV y consola.
- **Pruebas en el CI:**
  - `sim/wasm/prueba_demo.mjs` (Node, 20 verificaciones): la API, escritura con candados,
    prueba de lazo y ajuste 4-20 mA en la fibra. En el runner corre a 2574× el tiempo real
    (`banco_hart7`), 2390× (`lazo_vivo`) y 93× (`banco_analogico`);
  - `sim/wasm/prueba_navegador.mjs`: la página completa tamaño iPhone 13 en **WebKit (el motor
    de Safari)** y en Chromium, servida bajo `/HART-prueba-/` como GitHub Pages. Alimentar,
    buscar, escribir el TAG, exportar el CSV, corriente fija y su salida al ocultar la página,
    prueba de lazo, cambiar de escenario; sin errores, sin desbordes y sin ninguna petición a
    `/api/` que salga a la red. Las capturas quedan como artefacto del CI.
- **Encontró:** exportar JSON/CSV usa un enlace, no `fetch()`: en Pages bajaba un 404. Ahora
  `demo.js` arma el archivo en memoria.
- **Publicación:** el job `publicar-demo` la sube a GitHub Pages con cada push a `main`
  (repositorio público; Settings → Pages → Source: GitHub Actions).
- **Falta:** abrirla en Safari de un iPhone real.

---

# Ruta B: hardware (cuando tengas los materiales)

## H0 — Compras

Lista completa (materiales, herramienta y consumibles) en `docs/guia_fisica.md`.
Mientras llegan las piezas se sigue en la Ruta A.

## H1 — ESP32 solo (antes de fabricar la placa)

Conectar el DevKit por USB a la PC, subir `firmware/hart_diy` y verificar en el monitor
serie: la trama de prueba se decodifica en el ESP32 y el DSP tarda < 10 µs por muestra
(presupuesto: 26 µs). Prueba también la web del ESP32 en el teléfono sin la placa (la
medición marcará "sin ADS1115" y no dejará alimentar: correcto). Con un cable de GPIO25 a
GPIO34 se prueba el módem completo en el chip: `tone` + `cap` y `selftest 100`
(lista completa en `docs/firmware_esp32.md` §5).

## H2 — Fabricar y armar la placa

`docs/hardware.md` §4 (planchado, grabado, barrenos) y §5 (montaje en orden, MT3608
ajustado a 24.0 V antes de soldarlo, prueba de K1 antes de soldarlo).

## H3 — Puesta en marcha eléctrica y pruebas de S1/S2 en físico

`docs/hardware.md` §6 paso a paso. Después, con el mismo firmware:
- `fs` = 38 400 Hz ± 2 %; `selftest` 100/100 con 250 Ω entre LAZO+ y LAZO−; captura de
  1 s con media del ADC ≈ 1.32 V y picos en 1200/2200 Hz durante TX.
- Sin nada en bornes: `power on` → "no circula corriente", LED1 encendido, 22–23 V.
- 24 V externos en bornes: `power on` se niega y K1 no cierra.
- Transmisor de 4 hilos con JP2: `meas` muestra su corriente y `power on` se niega.
- Corto en bornes con `power on`: sobrecorriente en < 1 s; Q1 apenas tibio.
- ARMAR 24V en OFF: `power on` → "no apareció voltaje" y K1 abierto.

## H4 — Primer transmisor real (banco, modo ALIMENTAR)

- `scan` lo encuentra; `info` coincide con su placa de datos o con un comunicador.
- `pv` coincide con los mA medidos por la placa (± 0.05 mA) y con el % de rango.
- 200 transacciones seguidas sin fallas (o con reintentos exitosos).
- Web en el iPhone: escanear, PV en vivo, cambiar de modo, exportar.

## H5 — Calibración y escritura reales (banco, transmisor de pruebas)

- `cal ma` y `cal v` contra un multímetro patrón: ± 0.01 mA y ± 2 %.
- Con ESCRITURA en OFF nada sale; TAG/descriptor, rango y amortiguamiento se escriben y
  se releen; un equipo protegido se bloquea antes de transmitir.
- Prueba de lazo 4/12/20 mA: la placa coincide con el multímetro.
- Ajuste 4-20 mA: 4.000 y 20.000 mA ± 0.002 mA en el multímetro patrón, y el transmisor
  fuera de corriente fija al terminar.

Si algo de la Ruta B no coincide con su gemelo de la Ruta A, la diferencia está en el
hardware (o en el modelo de la placa virtual, que entonces se corrige).

# Simulación: la "placa virtual"

Objetivo: desarrollar y probar **todo el firmware sin tener ninguna pieza**. El mismo
código de aplicación que correrá en el ESP32 se compila también en la PC contra una
placa virtual: transmisores HART simulados, el lazo 4-20 mA, el elevador de 24 V, el
relevador, el ADS1115 y los interruptores. Cuando lleguen los materiales, el ESP32 solo
cambia las piezas de abajo (drivers); la lógica ya llega probada.

```
            ┌──────────────── código de aplicación (portable) ────────────────┐
            │  src/app/: HartMaster · Cli · Api (JSON) · página web · Settings │
            │  src/hart/: módem FSK · tramas · escritura con candados · trim · │
            │             LoopPower (enclavamientos)            ← ya probado   │
            └───────────────────────────┬──────────────────────────────────────┘
                                        │ interfaces src/hal/
                 ┌──────────────────────┴───────────────────────┐
     ESP32 (Ruta B, con la placa)                 PC (Ruta A, sin nada)
     hart_phy_esp32: ADC DMA + DAC/GPTimer        sim/: placa virtual
     meas_ads1115: Wire                           · canal HART (bytes o analógico)
     board_esp32: relevador, DIP, LED             · transmisores simulados
     web_esp32: WebServer                         · modelo eléctrico del lazo
     kv_nvs: Preferences                          · ADS1115 con errores y ruido
                                                  · CLI por teclado, web en localhost
                                                  · demo en el navegador (WebAssembly)
```

## 1. Interfaces de hardware (`firmware/hart_diy/src/hal/`)

Clases abstractas puras, sin Arduino. Ninguna pieza de `src/app/` ni de `src/hart/`
incluye nada del ESP32: solo estas interfaces.

| Interfaz | Responsabilidad | ESP32 | Placa virtual |
|---|---|---|---|
| `HartPhy` | transmitir una trama (no bloqueante), entregar bytes recibidos con error de paridad/marco, portadora, tasa real del ADC, captura de muestras | ADC continuo + `FskRx`; GPTimer + DAC + `FskTx`; TX_EN | canal simulado (modo bytes o analógico) |
| `MeasIO` | cuentas crudas del ADS1115: shunt (AIN0-1) y bornes (AIN2-3) | Wire a 0x48 | modelo del lazo + errores de ganancia/offset y ruido |
| `BoardIO` | relevador (GPIO19), DIP ESCRITURA (GPIO18), LED | GPIO | estado del escenario |
| `Clock` | `millis()` | `millis()` | reloj virtual (tiempo real o acelerado) |
| `KvStore` | guardar calibraciones y ajustes | NVS (`Preferences`) | archivo JSON |
| `Console` | texto de la CLI | Serial | stdin/stdout |
| `Worker` | (S5b) correr `run_current_trim()` / `run_loop_check()` a pasos con la App, sin correr nunca a la vez | tarea de FreeRTOS + 2 semáforos | `std::thread` que solo avanza en su turno (`tests/thread_worker.h`) |

`hart::LoopPowerIO` y `hart::TrimIO` (ya existen) se implementan **encima** de estas
interfaces, una sola vez, en `src/app/`.

## 2. Aplicación portable (`firmware/hart_diy/src/app/`)

- `HartMaster`: transacciones con escuchar-antes-de-hablar, timeout 400 ms, 2 reintentos,
  preámbulos (10 hasta el cmd 0, luego los del equipo), descarte del eco propio, manejo
  de burst y de otro maestro en el lazo.
- `DeviceCache`: lo leído de cada equipo (cmd 0, 13, 15, 20, …) para la UI y la
  exportación.
- `Cli`: intérprete de comandos; **el mismo** en el ESP32 (Serial) y en la PC (teclado).
- `Api`: `handle(método, ruta, cuerpo) → (código, JSON)`. El servidor web del ESP32 y
  el de la PC solo llaman a esta función.
- `ui_page.h`: la página web única (HTML+CSS+JS sin CDNs), generada desde `web/` por un
  script y guardada en el repositorio para que el ESP32 compile sin Python.
- `Settings`: calibraciones y ajustes en `KvStore`.
- `App`: arma todo y avanza con `tick(ahora)`; sin `delay()`.

## 3. La placa virtual (`sim/`)

Programa de PC `sim/placa_virtual` (C++17, mismo compilador que las pruebas):

```
placa_virtual --escenario banco_hart7            CLI interactiva (los mismos comandos del ESP32)
placa_virtual --escenario lazo_vivo --web 8080   además sirve la página en http://localhost:8080
placa_virtual --script sim/pruebas/s1_enclavamientos.txt   corre un guion y compara la salida
```

### 3.1 Modelo eléctrico (valores de `hardware/sim/resultados.txt`)

- Elevador: VSUP = 23.7 V con JP1 puesto y USB presente; FUENTE EXT: V − 0.7 V; gana la
  mayor (OR de diodos).
- Limitador: I ≤ 31 mA. Caída de la etapa interpolada de la tabla de SPICE: bornes a
  21.3 / 18.6 / 15.9 V con 4 / 12 / 20 mA.
- K1 cierra solo si GPIO19 = 1 **y** ARMAR 24V en ON **y** hay 5 V.
- Carga: R22 240 Ω del lado LAZO+ y shunt de 10 Ω del lado LAZO−; JP2 para 4 hilos.
- Transmisor de 2 hilos = sumidero de corriente con voltaje mínimo de arranque
  (p. ej. 10.5 V): debajo de eso la corriente cae (se resuelve el punto de operación).
- Lazo vivo (modo LAZO): fuente del DCS de 24 V + 250 Ω; con K1 abierto se ve el voltaje
  en bornes y 0 mA en el shunt.
- Fallas inyectables: corto en bornes, circuito abierto, voltaje externo, transmisor
  al revés, ADS1115 que no responde.
- ADS1115: cuentas = V / LSB del PGA, con error de ganancia y offset (para probar la
  calibración de 2 puntos) y ruido de ±2 cuentas.

### 3.2 Canal HART

- **Modo bytes** (rápido, por defecto en pruebas): las tramas viajan como bytes con los
  tiempos reales (1200 bps, ~9.17 ms por byte, RT1/RT2, preámbulos) y errores
  inyectables (byte dañado, sin respuesta, respuesta tardía).
- **Modo analógico** (`--analogico`): la trama del maestro pasa por `FskTx`, el equipo
  responde en FSK, todo se suma en el lazo con ruido y hum (60 Hz), pasa por el modelo
  del receptor y del ADC (`tests/sim_channel.h`) y se demodula con el mismo `FskRx` del
  ESP32. Sirve para portadora, niveles, ruido y la captura `cap`.

### 3.3 Transmisores simulados

Se reutiliza el transmisor simulado de las pruebas (lecturas **y** escrituras, DAC con
error), ya movido a un lugar compartido (`sim/devices/sim_device.h`) y extendido con: varios equipos (multidrop, direcciones
1–15), HART 5/6/7, modo burst, protección contra escritura, bloqueo local (código 16),
ocupado (32), respuestas lentas o ausentes, PV que cambia (rampa y ruido), corriente fija
y ajuste 4-20 mA que **mueven la corriente del lazo** (la ve el ADS1115 virtual), y un
**maestro primario** (DCS) que pregunta cada segundo, para probar el modo escucha y que
nunca choquemos con él.

### 3.4 Interruptores, puentes y tiempo

Todo lo físico se cambia por comandos que solo existen en la simulación:

```
sim escenario <nombre>         sim dip escritura on|off     sim dip armar on|off
sim jp1 on|off   sim jp2 on|off   sim fuente <V>|off        sim falla corto|abierto|externo <V>|ads|alreves|ninguna
sim pv <equipo> <valor>        sim ruido <mVpp>             sim tiempo x10|x1|paso <ms>
sim tx <mA>                    sim medir                    sim estado      sim reiniciar
sim equipos   sim hart <equipo> <falla> ...   sim dcs [on|off]   sim bus [reset]   sim espera
```

`sim tx` fija la corriente del transmisor (o de la salida de 4 hilos); `sim medir` es el
multímetro patrón (valores reales del modelo, para calibrar); `sim estado` muestra K1,
LED1, VSUP, puentes e interruptores; `sim reiniciar` reinicia el ESP32 conservando los
ajustes guardados. `sim pv` llegó con el canal HART en modo bytes (S2a); `sim ruido`, `sim hum`,
`sim senal`, `sim analogico` y `sim captura`, con el modo analógico (S2b). Uso y formato de
los guiones: [`sim/LEEME.md`](../sim/LEEME.md).

### 3.5 Escenarios (`sim/escenarios/*.json`)

| Escenario | Qué prueba |
|---|---|
| `sin_nada` | bornes al aire: modo escucha vacío, `power on` → "no circula corriente" |
| `banco_hart7` | ALIMENTAR con power bank, un transmisor de presión HART 7 |
| `banco_hart5_temp` | transmisor de temperatura HART 5 (comandos y tamaños distintos) |
| `fuente_ext` | FUENTE EXT de 24 V, JP1 quitado |
| `lazo_vivo` | modo LAZO: DCS 24 V + 250 Ω y maestro primario preguntando |
| `cuatro_hilos` | salida activa con JP2: medición y negativa a alimentar |
| `multidrop` | 3 equipos en direcciones 1–3, lazo fijo en 4 mA |
| `burst` | equipo en modo burst |
| `protegido` | equipo protegido contra escritura y uno con bloqueo local |
| `ruido_alto` | modo analógico con señal de 150 mVpp, ruido y hum |
| `fallas` | corto, abierto, voltaje externo y ADS1115 caído (enclavamientos) |

### 3.6 Web en la PC y en el teléfono

`placa_virtual --web 8080` sirve la misma página y la misma API que el ESP32 (con
`cpp-httplib`, una sola cabecera, licencia MIT). Desde la PC: `http://localhost:8080`;
desde el teléfono en la misma red WiFi: `http://<IP-de-la-PC>:8080` (la placa virtual
imprime sus direcciones al arrancar; en Windows hay que permitirla en el Firewall).

Hecho en S3 (detalle en `sim/LEEME.md`):

- `app::Api` arma cada respuesta en un búfer fijo de 24 KB (el mismo que tendrá el
  ESP32) con `JsonOut`, sin memoria dinámica. Las peticiones web y el reloj virtual nunca
  corren a la vez (un candado en la placa virtual).
- `LogConsole` copia a una bitácora todo lo que la App escribe en la consola. Así la
  página muestra los mismos mensajes que la CLI (`/api/log`), tal cual.
- Lectura en vivo (`HartService::start_live`): sobre todo cmd 1, con el cmd 3 cada 4 s y
  el cmd 2 cada 8 s. La PV se refresca ~2.1 veces/s. Se detiene sola 3 s después de la
  última petición y cede el paso a cualquier otra operación sin cortar la trama en el aire.
- `sim api` y `sim navegador` prueban la API en tiempo virtual (`pruebas/s3_api.txt`);
  `prueba_web.py` la prueba por HTTP en tiempo real (`make -C sim web-test`).

Hecho en S4:

- **Ajustes.** `Settings` vive en `KvStore` (NVS / el archivo de `--kv`) y se aplica al
  momento:
  - `tx_amp`, `dac_centro`, `cd_on` y `cd_off` van a la PHY con `HartPhy::set_modem()`; en
    la placa virtual se aplican cuando el lazo está en reposo, porque `FskRx::configure`
    reinicia el demodulador;
  - `maestro` va a `HartMaster::set_primary()`.

  `pruebas/s4_ajustes.txt` comprueba que de verdad cambian el canal analógico, y
  `make -C sim persistencia` que sobreviven a cerrar y volver a abrir `placa_virtual`.
- **Barrido.** `HartMaster::request(..., once_on_silence)`: en un barrido, una dirección
  callada se intenta una vez. 0..63 pasa de ~100 s a ~37 s (`multidrop_63`).

Hecho en S5a:

- **Un solo camino de escritura.** `WriteService` arma el `GuardContext` con lo real (DIP,
  identificación con cmd 0 + 15, protección, modo del lazo, bypass) y usa
  `hart::WriteSession`; `confirmar` vuelve a pasar `check_write()` con el contexto de ese
  momento. El maestro queda reservado y la trama sale por `HartMaster::request_write_()`,
  que solo `WriteService` puede llamar; `HartMaster::request()` rechaza lo que no sea una
  lectura conocida. La lectura en vivo cede el paso sin cortar la trama en el aire.
- **Comprobación del lado del equipo.** `sim equipos` cuenta las escrituras que le llegaron
  a cada transmisor simulado (`escrituras N`). Así los guiones verifican que con un candado
  cerrado no llega nada, además de que el mensaje sea el correcto.
- `pruebas/s5_escritura.txt` cubre cada candado, TAG / descriptor / rango /
  amortiguamiento escritos y releídos, avisos y errores del equipo, multidrop y lazo vivo.

Hecho en S5b:

- **Corriente fija con el vigilante.** `WriteService` lleva el equipo en corriente fija y la
  autorización con la que entró, y sale (cmd 40 con 0 mA):
  - con 'salir';
  - al cerrar u ocultar la página, o si la página deja de preguntar;
  - tras 5 min sin uso.
  Si la placa le cortó la alimentación, lo da por salido. El transmisor simulado pierde la
  corriente fija al quedarse sin energía, como uno real.
- **Prueba de lazo y ajuste con las funciones del núcleo tal cual.** Corren en un
  `hal::Worker` a pasos: la App le da el turno en su `tick()` y el trabajador se lo devuelve
  cada vez que pide una transacción, una espera o una medición. En la PC es un hilo, pero
  nunca corren a la vez: el resultado es determinista en tiempo virtual.
- `pruebas/s5b_corriente.txt` y `pruebas/s5b_ajuste.txt`:
  - el ajuste deja 4.000 y 20.000 mA ± 0.002 en el patrón;
  - se interrumpe con 'salir', con el DIP o al perder la página, y el equipo siempre sale de
    corriente fija;
  - la prueba de lazo con la placa y con el multímetro;
  - el modo experto.

### 3.7 Demo en el navegador (WebAssembly + GitHub Pages)

La placa virtual (`sim/placa.h`, la misma que usa `placa_virtual`) con la misma
`app::App` se compila con Emscripten a WebAssembly (`sim/wasm/demo.cpp`). Un flujo de
GitHub Actions la publica en GitHub Pages: cualquiera la abre desde el teléfono y "usa" el
comunicador con transmisores simulados, sin instalar nada.

- **La página es la misma** que sirve el ESP32: `tools/gen_demo.py` copia
  `web/index.html` sin cambios y solo agrega al final del `<head>` `hart_demo.js` (el
  módulo de Emscripten) y `sim/wasm/demo.js`.
- `demo.js` cambia `fetch()` y `navigator.sendBeacon()` **solo para las rutas `/api/...`**:
  en lugar de ir a la red llaman a `demo_api(método, ruta, cuerpo)`, que es la misma
  `app::Api::handle()` del servidor web. La página no sabe que está en una demo; también la
  salida de corriente fija al ocultar la página (CLAUDE.md §2.3) pasa por ahí.
- El reloj virtual avanza con el tiempo real (`demo_avanzar` cada 40 ms; si la pestaña
  estuvo en segundo plano no se pone al día de golpe).
- **Sin hilos**: GitHub Pages no puede mandar las cabeceras COOP/COEP que piden los hilos
  de WebAssembly. La prueba de lazo y el ajuste 4-20 mA (`hal::Worker`) corren en una
  **fibra** de Emscripten (ASYNCIFY): `resume()` y `yield()` cambian de pila como los
  semáforos de FreeRTOS en el ESP32 y el hilo a turnos en la PC.
- Un **panel de la demo** (arriba de la página) elige el escenario (se guarda en el
  teléfono y empieza de cero), mueve el DIP ESCRITURA, pone la PV del transmisor y tiene una
  consola con los mismos comandos que el monitor serie (más `sim ...`). Los escenarios con
  canal analógico se marcan porque son más pesados para un teléfono.
- Los ajustes y la calibración viven solo en memoria: al recargar empieza de cero.

Compilar y probar en la PC (necesita Emscripten; `sim/LEEME.md`):
`make -C sim wasm` arma `sim/build/demo/` y `make -C sim wasm-test` la prueba con Node
(`sim/wasm/prueba_demo.mjs`: escenarios, la API, una escritura con candados, la prueba de
lazo y el ajuste por la fibra, y cuántas veces el tiempo real corre cada escenario).
`sim/wasm/prueba_navegador.mjs` abre la demo ya compilada en un navegador de verdad, tamaño
iPhone, con **WebKit (el motor de Safari)** y Chromium, servida bajo `/HART-prueba-/` como
GitHub Pages: alimentar, buscar, escribir el TAG, exportar el CSV, corriente fija y su salida
al ocultar la página, la prueba de lazo en la fibra, cambiar de escenario, sin errores, sin
desbordes y sin ninguna petición a `/api/` que salga a la red.

Publicarla: el job `demo` del CI la compila y la prueba en cada PR; `publicar-demo` la sube
a GitHub Pages solo con un push a `main` y el repositorio público. Una vez en GitHub:
Settings → Pages → Build and deployment → Source: **GitHub Actions**. La dirección queda
`https://<usuario>.github.io/<repositorio>/` (se puede abrir con `?escenario=lazo_vivo`).

## 4. Pruebas

- **Unitarias** (`tests/`): 150 del núcleo, `app_tests`, `master_tests` (`HartMaster`,
  `HartService`, pruebas del módem) y `api_tests` (`Api`, `JsonOut`, bitácoras, `Settings`,
  escritura con candados) y `drv_tests` (S6: lo portable de los drivers del ESP32, bloques
  TYPE1, tasa real y ADS1115). Los drivers mismos (`src/esp32/`) solo los compila
  arduino-cli: `docs/firmware_esp32.md`.
- **Guiones de escenario** (`sim/pruebas/*.txt`): comandos y la salida esperada
  (expresiones regulares), en tiempo acelerado. Cada prueba de aceptación de hardware de
  `docs/PLAN.md` tiene su gemela en simulación, así en la Ruta B solo queda verificar lo
  eléctrico y lo analógico.
- **API**: `sim/pruebas/s3_api.txt` (tiempo virtual) y peticiones HTTP contra
  `placa_virtual --web` en el CI (`make -C sim web-test`, también una escritura completa y la
  salida de corriente fija como la manda `navigator.sendBeacon`).
- **UI**: `tools/capturas_web.js` toma capturas de la página con Chromium sin pantalla, en
  tamaño de teléfono, para revisar los PR (`docs/img/s3_*.png`, `s4_*`, `s5_*`, `s5b_*`). Falla si
  la página se sale por la derecha (en un teléfono, eso deja cortados los diálogos).
- **Demo** (S7): `sim/wasm/prueba_demo.mjs` prueba con Node el módulo WebAssembly ya
  compilado, como lo usa la página; `sim/wasm/prueba_navegador.mjs`, la página completa en
  WebKit y Chromium tamaño iPhone (capturas como artefacto del CI).
- **CI**: `make -C tests test`, `make -C sim test` y `web-test`, compilación para ESP32 y
  la demo WebAssembly (compilada y probada; se publica desde `main`).

## 5. Lo que la simulación NO puede comprobar (queda para la Ruta B)

- Tasa real y fluctuación del ADC continuo del ESP32 y su DMA; la salida real del DAC.
- Niveles, ruido y forma de onda del front-end armado; el filtro Sallen-Key real.
- El MT3608, el limitador, el relevador y la temperatura reales.
- La exactitud real del ADS1115 (por eso se calibra contra un multímetro).
- El WiFi del ESP32 con el teléfono, y transmisores reales con sus particularidades.

Por eso la Ruta B empieza con las mismas pruebas que ya pasaron en simulación: si algo
difiere, la diferencia está en el hardware, no en la lógica.

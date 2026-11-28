# Placa virtual (Ruta A)

`placa_virtual` corre en la PC la **misma** aplicación que correrá el ESP32
(`firmware/hart_diy/src/app/`), conectada a un modelo eléctrico de la placa v2 en lugar
del hardware. Diseño completo en [`docs/simulacion.md`](../docs/simulacion.md).

```
firmware/hart_diy/src/hal/   interfaces (BoardIO, MeasIO, Clock, KvStore, Console, HartPhy)
firmware/hart_diy/src/app/   App: Meas, BoardLoopPowerIO, WriteSwitch, Cli, ajustes,
                             HartMaster, DeviceCache, HartService (S2), Api y la página (S3)
sim/hal_sim.h, kv_archivo    las interfaces implementadas en la PC
sim/modelo_placa.*           modelo eléctrico (valores de SPICE) + ADS1115 virtual con errores
sim/canal_hart.*             canal HART en modo bytes: bus, PhyBytes, equipos y DCS (S2)
sim/phy_analogica.*          canal HART en modo analógico: FSK, ruido, front-end y ADC (S2b)
sim/devices/sim_device.h     transmisor HART simulado (lo comparte tests/)
sim/placa.h                  la placa: Firmware (la App con sus piezas) + Placa (modelo, canal, consola)
sim/placa_virtual.cpp        programa: CLI interactiva, ejecutor de guiones y servidor web (S3)
sim/wasm/                    la demo en el navegador (S7): demo.cpp (Emscripten), demo.js, pruebas (Node y navegador)
sim/servidor_web.*           servidor HTTP con cpp-httplib (sim/third_party/, licencia MIT)
sim/prueba_web.py            prueba HTTP en tiempo real contra placa_virtual --web (CI)
sim/escenarios/*.json        qué hay conectado en bornes, puentes e interruptores
sim/pruebas/*.txt            guiones de aceptación (uno por fase)
```

## Compilar y correr

Linux, macOS, WSL o Windows con g++ (WinLibs/MSYS2):

```
make -C sim                                  # compila sim/placa_virtual
make -C sim test                             # todos los guiones de sim/pruebas/ y las capturas con tools/hart_decode
make -C sim capturas-py                      # las mismas capturas con tools/analyze_capture.py (numpy, scipy)
sim/placa_virtual --escenario banco_hart7    # CLI interactiva en tiempo real
sim/placa_virtual --escenario banco_hart7 --kv ajustes.json   # guarda la calibración en un archivo
sim/placa_virtual --script sim/pruebas/s1_enclavamientos.txt -v   # un guion, mostrando toda la salida
sim/placa_virtual --escenario banco_hart7 --web 8080   # ademas sirve la pagina y la API (S3)
make -C sim web-test                         # la API por HTTP en tiempo real (Python sin extras)
make -C sim persistencia                     # ajustes y calibracion entre dos procesos (mismo --kv; parte de 'test')
make -C sim wasm                             # la demo en WebAssembly -> sim/build/demo (necesita em++)
make -C sim wasm-test                        # la prueba de la demo con Node
```

En la CLI funcionan los mismos comandos que en el ESP32 (`help`) y además los de
simulación (`sim help`). Por ejemplo, una sesión de banco:

```
> power on
GPIO19 en alto (K1 cierra si ARMAR 24V esta en ON); verificando el lazo en 300 ms...
[lazo] lazo alimentado por la placa
> meas
I=12.113 mA  V=18.50 V  modo=ALIMENTAR (K1 cerrado)  ESCRITURA=OFF
> sim medir
patron: I=12.000 mA (multimetro en serie)  V=18.580 V (en bornes)  I_shunt=12.000 mA
```

La diferencia entre `meas` y `sim medir` es a propósito: la placa virtual tiene un
shunt de 10.06 Ω y un ADS1115 con error de ganancia y offset, como una placa real sin
calibrar. `cal ma` y `cal v` la corrigen.

## Comandos de la placa (S1)

| Comando | Qué hace |
|---|---|
| `meas [crudo]` | mA del lazo, V en bornes, modo (LAZO/ALIMENTAR) y DIP ESCRITURA; `crudo` agrega cuentas del ADS1115 |
| `power on` / `power off` | pide el modo ALIMENTAR (hart::LoopPower decide con sus enclavamientos) o regresa a LAZO |
| `cal ma <ref1> <ref2>` | calibración de 2 puntos de mA: mide el punto 1 al momento (el lazo debe estar en `ref1`) |
| `cal v <ref1> <ref2>` | igual para el voltaje en bornes (voltímetro en LAZO+/LAZO−) |
| `cal sig` | mide el punto 2 cuando ya llevaste el lazo a `ref2` |
| `cal cancel` / `cal borrar` / `cal` | cancela / vuelve a la calibración de fábrica / muestra la actual |
| `set` | (S4) muestra los ajustes con sus rangos; la clave del WiFi nunca se muestra |
| `set <clave> <valor>` | cambia, guarda y aplica: `tx_amp` (30..70), `dac_centro` (80..124), `cd_on` (100..330), `cd_off` (60..cd_on−10), `maestro` (secundario\|primario), `wifi_ssid`, `wifi_clave` (8..63) |
| `set cd <on> <off>` | los dos umbrales de portadora juntos |
| `set fabrica` | ajustes de fábrica (la calibración de mA/V no cambia; para eso `cal borrar`) |

Flujo de `cal ma` en el banco (igual en el ESP32): fija el transmisor en 4 mA (en la
placa virtual: `sim tx 4`), `cal ma 4.000 20.000`, espera el mensaje del punto 1, lleva
el transmisor a 20 mA (`sim tx 20`), `cal sig`. Si los puntos quedan muy juntos o la
ganancia sale fuera de 0.5–1.5, no se guarda y se explica por qué.

## Comandos HART de la placa (S2)

Todos son de **lectura**: el maestro solo manda comandos de lectura conocidos
(`hart::is_read_command()`); las escrituras llegan en S5, con sus candados. Las
operaciones no bloquean: el resultado sale cuando termina (en un guion, usa `sim espera`).

| Comando | Qué hace |
|---|---|
| `scan [max]` | busca equipos en las direcciones 0..max (por defecto solo la 0, como un comunicador de mano). En un barrido (max > 0) una dirección que no contesta se intenta una vez; si se oye algo, se reintenta: 0..15 en ~10 s y 0..63 en ~37 s |
| `info [dir]` | fabricante, tipo, ID, TAG, TAG largo, descriptor, fecha, mensaje, rango, unidades, amortiguamiento, protección, sensor |
| `pv [dir]` | PV, corriente y % que reporta el equipo, contra los mA que mide la placa |
| `status [dir]` | estado adicional (cmd 48) y estado del equipo |
| `raw <dir> <cmd> [hex]` | manda una lectura y muestra la respuesta; rechaza escrituras y lo que no sea lectura conocida |
| `bench <n> [dir]` | n lecturas seguidas del cmd 3: % a la primera, % con reintentos, fallas por tipo |
| `sniff on\|off` | modo escucha: muestra todas las tramas del lazo y la placa NO transmite |
| `stats` / `stop` | estadísticas del maestro / cancela la operación en curso |

## Pruebas del módem (S2b)

Las mismas que tendrá el ESP32 (`src/app/modem_tools`). Necesitan una PHY con muestras: en
la placa virtual, un escenario analógico (con la sección `analogico`).

| Comando | Qué hace |
|---|---|
| `fs` | tasa REAL del ADC y la que usa el demodulador; avisa si se sale de ±2 % |
| `level [s]` | % del tiempo con portadora, pico y piso de ruido en cuentas y en mVpp del lazo (cuentas ≈ 1.65 × mVpp) |
| `cap <s>` | captura cruda del ADC (1 o 2 s): `#CAPTURE fs=<Hz> n=<N> gpio=34`, cuentas, `#END`; corre junto con lo demás |
| `tone 1200\|2200 <ms>` | tono de prueba con el mismo DAC; se niega en un lazo vivo, en modo escucha y con portadora |
| `selftest [n]` | n tramas propias (cmd 11 de difusión con un TAG que no existe: nadie responde) que el propio receptor debe decodificar |

`tools/hart_decode` y `tools/analyze_capture.py` ignoran las líneas con texto dentro de una
captura (un mensaje del firmware que se coló entre las muestras): solo leen cuentas.

## Comandos de simulación

| Comando | Qué hace |
|---|---|
| `sim escenario <nombre>` | carga `escenarios/<nombre>.json` y reinicia el ESP32 |
| `sim reiniciar` | reinicia el ESP32; la calibración guardada se conserva |
| `sim estado` | K1 real, LED1, GPIO19, VSUP, JP1/JP2, ARMAR, ESCRITURA, carga y falla |
| `sim medir` | multímetro patrón: corriente real en serie y voltaje real en bornes |
| `sim dip escritura\|armar on\|off` | interruptor SW1 |
| `sim jp1\|jp2 on\|off` | puentes BOOST y 4 HILOS |
| `sim fuente <V>\|off` | FUENTE EXT en J3 |
| `sim falla corto\|abierto\|externo <V>\|ads\|alreves\|ninguna` | fallas en bornes o ADS1115 que no responde |
| `sim tx <mA>` | corriente del transmisor de 2 hilos (o de la salida de 4 hilos) |
| `sim tiempo paso <ms>` | avanza el reloj virtual (guiones) |
| `sim tiempo x1\|x10\|x<n>` | velocidad del reloj en modo interactivo |
| `sim espera [max_ms]` | avanza el reloj hasta que termina la operación HART en curso |
| `sim equipos` | equipos HART del escenario: dirección, TAG, PV, salida en mA, `FIJA x mA` si está en corriente fija, fallas, contadores (`escrituras N`: las escrituras que le **llegaron** al equipo) |
| `sim pv <equipo> <valor>` | PV de un equipo (su corriente la sigue; libera la salida forzada) |
| `sim hart <equipo> sin_respuesta\|burst\|protegido\|bloqueo on\|off` | fallas y modos del equipo |
| `sim hart <equipo> checksum\|ocupado <n>` | las siguientes n respuestas con checksum malo / código 32 |
| `sim hart <equipo> lento <ms>` | tiempo de respuesta del equipo (normal 20 ms; STO = 256.7 ms) |
| `sim dcs [on\|off]` | maestro primario del escenario: transacciones, OK, fallas, reintentos |
| `sim bus [reset]` | tramas en el lazo y **choques** (dos transmisiones encimadas) |
| `sim analogico` | canal analógico: señal de los equipos, ganancia de TX, ruido, hum, bytes demodulados |
| `sim ruido <mVrms>` / `sim hum <Vpp> [Hz]` / `sim senal <mVpp>` | cambian el canal analógico en vivo |
| `sim captura <archivo>` | guarda la última captura de `cap` (`#CAPTURE` … `#END`) para los decodificadores |
| `sim api GET\|POST <ruta> [json]` | una petición a la API web, sin servidor (p. ej. `sim api GET /api/pv?addr=0`, `sim api POST /api/power {"on":true}`; el JSON sin espacios) |
| `sim navegador <ms> [dir]` | hace lo que la página durante `<ms>` (`/api/state` y `/api/pv` cada 300 ms) y cuenta cuántas veces cambió la PV |

Con equipos HART en el escenario, `sim tx <mA>` fuerza la salida del equipo 1 (como el
transmisor en prueba de lazo desde sus botones) y `sim pv 1 <valor>` la libera.

## La página web y la API (S3)

```
make -C sim
sim/placa_virtual --escenario banco_hart7 --web 8080
[web] pagina y API en http://localhost:8080
[web] desde el telefono (misma red WiFi): http://192.168.1.50:8080
```

- **En la PC**: abre `http://localhost:8080`.
- **En el teléfono**: conéctalo a la misma red WiFi que la PC y abre la dirección que
  imprime la placa virtual (`http://<IP-de-tu-PC>:8080`). En Windows, la IP sale con
  `ipconfig` (la de "Adaptador de LAN inalámbrica Wi-Fi"), y la primera vez hay que permitir
  `placa_virtual` en el aviso del Firewall (redes privadas). Si no carga, revisa que el
  teléfono no esté en datos móviles ni en una red de invitados aislada.
- Con el ESP32 (S6) será igual, pero conectándote al WiFi de la placa.
- La CLI sigue funcionando mientras tanto (por ejemplo `sim pv 1 650` para mover la PV y
  verla en la página, o `sim escenario lazo_vivo` para ver el enclavamiento). Ctrl+C sale.
- `--host 127.0.0.1` la deja solo para la PC.

La página es `web/index.html` (un solo archivo, sin CDNs, < 80 KB); `tools/gen_ui_page.py`
la convierte en `firmware/hart_diy/src/app/ui_page.h`, que es lo que sirven el ESP32 y la
placa virtual. Si cambias la página, corre `python3 tools/gen_ui_page.py` (el CI lo revisa
con `--check`).

| Ruta | Qué hace |
|---|---|
| `GET /` | la página |
| `GET /api/state` | todo lo de la pantalla principal: medición, modo, K1, último aviso del lazo, DIP ESCRITURA, portadora, escaneo, equipos |
| `GET /api/meas` | mA, V, modo, K1 y el último aviso del lazo |
| `POST /api/power {"on":true\|false}` | ALIMENTAR o LAZO por `hart::LoopPower`; 409 si se negó, con el texto de `loop_event_text()` |
| `POST /api/scan {"max":N}` / `GET /api/scan` | escanea 0..N (202) / avance y equipos |
| `GET /api/device?addr=N` | todo lo leído del equipo; si falta algo, lanza la lectura (`info`) |
| `GET /api/pv?addr=N` | lectura **en vivo**: la empieza o la renueva y devuelve PV, mA, %, SV/TV/QV, estado y la corriente medida por la placa |
| `POST /api/sniff {"on":…}` / `GET /api/sniff?since=S` | modo escucha / tramas oídas, descritas |
| `GET /api/log?since=S` | los mismos mensajes que la CLI |
| `GET /api/stats` / `POST /api/stop` | estadísticas del maestro / cancela la operación |
| `GET /api/export?fmt=json\|csv[&addr=N]` | inventario (descarga; CSV con BOM para Excel) |
| `GET /api/settings` / `POST /api/settings {...}` | (S4) ajustes con rangos y valores de fábrica / cambia uno o varios, todo o nada (400 con el porqué). La clave del WiFi nunca sale |
| `POST /api/settings/fabrica` | (S4) ajustes de fábrica |
| `GET /api/cal` / `POST /api/cal {"accion":…}` | (S4) calibración de 2 puntos: `iniciar` (con `tipo`, `ref1`, `ref2`), `siguiente`, `cancelar`, `borrar` |
| `GET /api/level` / `POST /api/level {"s":2}` | (S4) nivel de la señal: % con portadora, pico y piso en mVpp, umbrales |
| `GET /api/log?fmt=txt` | (S4) la bitácora (128 líneas) como archivo de texto; en JSON va en páginas de 40 (`"mas"`) |
| `POST /api/write/prepare {"dir":0,"campo":"tag","valor":"PT-102","bypass":false}` | (S5) pasa los candados y prepara: devuelve antes → después, riesgo, `token` y `vence_ms`. 409 con `{"error","codigo"}` si un candado no pasa (el texto es `guard_text()` tal cual); 400 si el dato no sirve |
| `POST /api/write/commit {"token":N}` | (S5) vuelve a pasar los candados con lo de **ese** momento y la envía (202); el resultado llega en `GET /api/write` |
| `POST /api/write/cancel` | (S5) descarta la escritura preparada |
| `POST /api/write/salir {"motivo":"..."}` | (S5b) sale de corriente fija o interrumpe la prueba / el ajuste; acepta `text/plain` (sendBeacon) |
| `POST /api/write/medido {"ma":4.012}` | (S5b) la lectura del multímetro que pide la prueba o el ajuste |
| `GET /api/write` | (S5) estado (`libre`, `pendiente`, `enviando`, `releyendo`, `listo`, `operando`), lo pendiente con los segundos que le quedan, `fija` (equipo, mA, cuándo sale sola), `operacion` (paso, si espera la lectura del multímetro) y el último resultado: código, clase, eco, antes, releído, puntos de la prueba o el ajuste |

**Lectura en vivo.** Mientras la página la pida (cada 300 ms; se detiene sola 3 s después
de la última petición), la placa lee sin parar al equipo elegido. Usa el cmd 1, que tiene
la respuesta más corta (~0.43 s por transacción a 1200 bps). El cmd 3 (mA y SV/TV/QV) va
cada 4 s y el cmd 2 (% del rango) cada 8 s. Así la PV se refresca unas 2.1 veces por
segundo; es lo más que da HART a 1200 bps sin dejar de leer la corriente. Cualquier
operación (escanear, `info`, la CLI) la interrumpe sin cortar la trama que está en el aire.

**Escrituras.** La única ruta que escribe es `/api/write/*`, y por dentro es la misma que la
CLI (`WriteService`, ver abajo). Todo lo demás que lanza la API son lecturas de la lista blanca
`hart::is_read_command()` (`tests/test_api.cpp` lo verifica trama por trama).

## Escritura con candados (S5)

Toda escritura pasa por `app::WriteService` (`firmware/hart_diy/src/app/write_service.*`), que
usa `hart::check_write()` y `hart::WriteSession` del núcleo. No hay otro camino: el maestro
solo manda una escritura si `WriteService` lo reservó (`HartMaster::request_write_()` es
privada), y `HartMaster::request()` rechaza todo lo que no sea una lectura conocida.

```
> sim dip escritura on
> scan
> info                                   (cmd 0 + cmd 15: sin esto no se prepara nada)
> wr 0 rango 0 600 kPa
[escritura] preparada para dir 0 'PT-101' (ID 123456): cmd 35 (Escribir rango de la PV (LRV/URV)): rango 0 .. 1000 kPa -> rango 0 .. 600 kPa
[escritura] Riesgo: cambia la medicion que ve el DCS. Confirma con 'confirmar 44036' antes de 30 s (o 'cancelar')
> confirmar 44036
[escritura] dir 0 'PT-101' cmd 35: OK (eco correcto). Antes: rango 0 .. 1000 kPa. Releido: rango 0 .. 600 kPa (coincide)
```

| Comando | Qué hace |
|---|---|
| `wr <dir> <campo> <valor...> [bypass] [experto] [placa\|multimetro]` | prepara: candados, petición armada por el núcleo, antes → después y el código de confirmación (las banderas van al final, en cualquier orden) |
| `confirmar <código>` | la envía si los candados siguen pasando **ahora**, es el mismo equipo y no pasaron 30 s |
| `cancelar` | descarta la escritura preparada (o interrumpe la prueba de lazo / el ajuste) |
| `salir` | (S5b) sale de corriente fija (cmd 40 con 0 mA) o interrumpe la prueba de lazo / el ajuste, que salen solos |
| `medido <mA>` | (S5b) lo que marca tu multimetro, cuando la prueba de lazo o el ajuste lo piden |

Campos: `tag` (cmd 18), `descriptor` (18), `fecha` dd/mm/aaaa (18), `mensaje` (17), `tag_largo`
(22, HART 6+), `ensamble` (19), `rango <LRV> <URV> [unidades]` (35), `unidades` (44),
`amortiguamiento <s>` (34), `funcion lineal|raiz` (47), `cero` (43), `lrv_actual` (37),
`urv_actual` (36). El texto se pasa a mayúsculas y sin acentos (Packed ASCII).

Candados (todos, en `prepare` y otra vez en `confirmar`): `HART_ALLOW_WRITES = 1`, DIP
ESCRITURA en ON, equipo identificado en esta sesión (cmd 0 + 15) y no protegido, código de
confirmación del mismo equipo y < 30 s, y en modo **LAZO** (lazo vivo) los campos que cambian
la medición o la corriente piden `bypass` al final (en la página, la casilla "lazo en manual /
bypass autorizado"). Si un candado no pasa, el mensaje es `guard_text()` tal cual. Después de
escribir siempre se relee (cmd 13/12/20/16/15) y se muestra antes / después / releído; el
código del equipo se interpreta con `classify_rc()` (OK, AVISO 8/14, ERROR, OCUPADO) y el eco
con `echo_matches()`. Todo queda en la bitácora con `[escritura]`.

### Salida 4-20 mA y modo experto (S5b)

| Campo | Qué hace |
|---|---|
| `corriente <mA>` | cmd 40: corriente fija de 3.5 a 23 mA con `FixedCurrentWatchdog`; `corriente 0` sale por el camino normal (sirve para un equipo que ya estaba fijo, p. ej. después de un reinicio de la placa: `info` lo muestra en `estado: 0x08`) |
| `prueba_lazo [mA...] [espera <s>]` | `hart::run_loop_check()`: fija cada punto (de fábrica 4 8 12 16 20, 5 s), mide y al final sale de corriente fija |
| `ajuste_ma` | `hart::run_current_trim()`: fija 4 y 20 mA y corrige el cero y la ganancia (cmd 45/46) hasta ± 0.002 mA; al final, y también si falla o se interrumpe, sale de corriente fija |
| `direccion <0..63>` | cmd 6 (**experto**): 0 = salida 4-20 mA activa; otra = multidrop (salida fija en 4 mA). Se comprueba con un cmd 0 en la dirección nueva y lo leído del equipo se muda con él |
| `reset` | cmd 42 (**experto**): reinicia el equipo; se relee 3 s después |
| `crudo <cmd> [hex]` | (**experto**) lo que el firmware no sabe armar: específicos 128..253, 254/255 y desconocidos. Se niega para lecturas y para los comandos que el firmware arma (p. ej. el 40 va siempre con el vigilante) |

**Corriente fija.** Sale (cmd 40 con 0 mA) con `salir`, si la pidió la página y la cierras u
ocultas (`navigator.sendBeacon` → `/api/write/salir`) o deja de preguntar 10 s
(`HART_FIXED_CURRENT_WEB_LOST_MS`), tras 5 min sin uso (`HART_FIXED_CURRENT_IDLE_MS`), o si se
corta la alimentación que da la placa (el transmisor se apaga y vuelve con su salida normal). La
salida usa la autorización con la que se **entró**: sale aunque después apaguen el DIP ESCRITURA,
y esa autorización no sirve para ninguna otra escritura. En modo escucha no transmite ni para
salir: avisa y sale al apagar la escucha. Un solo equipo en corriente fija a la vez.

**Prueba de lazo y ajuste.** `run_loop_check()` y `run_current_trim()` del núcleo se usan tal
cual (ya salen de corriente fija en todos los caminos). Corren en un trabajador a pasos
(`hal::Worker`: en la PC un hilo que solo avanza cuando la App le da el turno; en el ESP32 una
tarea de FreeRTOS). Cada petición que arman pasa por `check_write()` con el contexto de ese
momento: si apagan el DIP a la mitad, no sale nada más que la salida de corriente fija. La
corriente real la da la placa (calibra antes con `cal ma`) o tu multímetro: la placa escribe
`fijado X mA: escribe lo que marca tu multimetro` y esperas `medido <mA>`. `auto` usa la placa
si la corriente pasa por su shunt (ALIMENTAR o 4 HILOS) y el multímetro en LAZO.

## La demo en el navegador (S7)

La misma placa virtual compilada a WebAssembly con Emscripten y publicada en GitHub Pages
por el CI: se abre en el teléfono sin instalar nada. La página es la misma que sirve el
ESP32; `demo.js` cambia `fetch()` de `/api/...` por la API de la placa virtual y agrega un
panel para elegir el escenario, mover el DIP ESCRITURA, poner la PV y usar la consola.
Diseño en [`docs/simulacion.md`](../docs/simulacion.md) §3.7.

Para compilarla en la PC hace falta [Emscripten](https://emscripten.org) (emsdk, ~1 GB; el
CI usa la versión 6.0.13) y Node para la prueba:

```
git clone https://github.com/emscripten-core/emsdk.git && cd emsdk
./emsdk install 6.0.13 && ./emsdk activate 6.0.13 && source ./emsdk_env.sh && cd ..
make -C sim wasm          # sim/build/demo: index.html, hart_demo.js, hart_demo.wasm, demo.js
make -C sim wasm-test     # node sim/wasm/prueba_demo.mjs sim/build/demo
node sim/wasm/prueba_navegador.mjs sim/build/demo capturas chromium   # la página en Chromium (Playwright)
python3 -m http.server -d sim/build/demo 8000   # y abre http://localhost:8000
```

`?escenario=lazo_vivo` en la dirección elige el escenario al abrir. Los ajustes y la
calibración viven en memoria: al recargar empieza de cero.

## Escenarios

| Escenario | Qué hay en bornes |
|---|---|
| `sin_nada` | nada; JP1 puesto, ARMAR en ON |
| `banco_hart7` | transmisor de 2 hilos a 12 mA (arranque 10.5 V), modo ALIMENTAR con power bank |
| `lazo_vivo` | lazo del DCS de 24 V + 250 Ω con el transmisor a 12 mA; ARMAR en ON **a propósito** |
| `cuatro_hilos` | salida activa de 4 hilos a 4 mA con JP2 puesto; ARMAR en ON a propósito |
| `fallas` | transmisor de 2 hilos (sin HART), para inyectar fallas con `sim falla ...` |
| `multidrop` | 3 transmisores HART 7 en las direcciones 1, 2 y 3, cada uno fijo en 4 mA |
| `multidrop_63` | 5 transmisores en 0..63: HART 7 en 4, 22, 47 y 63, y uno HART 5 en la 9 (para el barrido 0..63) |
| `burst` | transmisor HART 7 en modo burst (cmd 3) con la PV en rampa |
| `banco_hart5_temp` | transmisor de temperatura HART 5 (cmd 0 de 12 bytes, sin TAG largo) |
| `protegido` | 2 equipos: uno protegido contra escritura y otro con bloqueo local (para S5) |
| `autoprueba_250` | **analógico**: 250 Ω entre LAZO+ y LAZO−, modo LAZO, sin transmisor (el montaje de la autoprueba de H3) |
| `banco_analogico` | **analógico**: transmisor HART 7 de 1 mApp en ALIMENTAR (290 mVpp en el lazo) |
| `ruido_alto` | **analógico**: 150 mVpp, transmisor −1 % en frecuencia, hum de 0.5 Vpp, 3 mVrms, 10 cuentas de ruido en el ADC y su reloj +1.5 % |

En `banco_hart7` el transmisor es HART 7 (`PT-101`, PV 500 kPa = 12 mA); en `lazo_vivo`
es `FT-205` y el DCS (maestro primario) lo lee cada segundo.

Claves del JSON: `carga` (`nada`, `tx2`, `tx4`, `lazo_vivo`), `tx_ma`, `tx_vmin`,
`tx4_vmax`, `dcs_v`, `dcs_ohm`, `jp1`, `jp2`, `dip_armar`, `dip_escritura`,
`fuente_ext_v`, `usb`, `semilla` y, opcional, `placa` con los errores de la placa:
`shunt_ohm`, `divisor`, `ads_gan_ma`, `ads_off_ma`, `ads_gan_v`, `ads_off_v`, `ads_ruido`.

Equipos HART (`equipos`: lista): `tag`, `descriptor`, `mensaje`, `tag_largo`, `poll`,
`hart` (5/6/7), `fabricante`, `tipo`, `id`, `preambulos`, `pv`, `unidades`, `lrv`, `urv`,
`amortiguamiento`, `sv`, `unidades_sv`, `sensor_lo`, `sensor_hi`, `serie_sensor`,
`span_minimo`, `corriente_lazo`, `dac_a`, `dac_b` (error de su salida analógica),
`demora_ms`, `burst`, `burst_cmd`, `protegido`, `bloqueo`, `pv_rampa`, `pv_ruido`. La
corriente del lazo es la suma de las salidas de los equipos, y un equipo sin
alimentación no contesta. Maestro primario: `dcs` con `periodo_ms`, `cmd` y `poll`.

Canal analógico (`analogico`; si existe la sección, el escenario usa la PHY analógica):
`senal_mvpp` (o `amplitud_ma`, que se multiplica por la impedancia del modo), `dcs_mvpp`,
`tono_err`, `hum_vpp`, `hum_hz`, `ruido_mvrms`, `adc_ruido`, `fs_err`, `semilla`. Carga
`resistencia` con `resistencia_ohm`: un resistor solo en bornes.

## Guiones (`pruebas/*.txt`)

```
# comentario
== título de la sección
> comando                 ejecuta (de la placa o "sim ...") y guarda su salida
? regex                   alguna línea de esa salida debe coincidir
! regex                   ninguna línea debe coincidir
?num regex min max        el primer grupo de la regex debe quedar en [min, max]
?set nombre regex         como ?, y guarda el primer grupo; ${nombre} se reemplaza en las
                          siguientes líneas '>' (p. ej. ?set t confirmar ([0-9]+) y > confirmar ${t})
```

Lo que pasa durante `sim tiempo paso <ms>` (eventos `[lazo]`, `[cal]`, `[placa]`) es la
salida de ese comando. El guion termina con `RESULTADO <archivo>: N verificaciones OK,
M fallas` y sale con código 1 si algo falló (así lo usa el CI).

## Modelo eléctrico (de `hardware/sim/resultados.txt`)

- VSUP = 23.7 V con JP1 y USB; FUENTE EXT − 0.7 V; gana la mayor (OR de diodos).
- Voltaje en bornes del transmisor interpolado de la tabla de SPICE: 21.31 / 18.58 /
  15.92 V a 4 / 12 / 20 mA (≈ 22.7 V en vacío), corrido con VSUP. Límite: 30.7 mA.
- K1 cierra solo con GPIO19 = 1, ARMAR en ON y 5 V. Polo 1: VOUT → R22 → LAZO+;
  polo 2: LAZO− → shunt → GND. JP2 une R22 con el shunt. LED1 = bobina energizada.
- Transmisor de 2 hilos: sumidero de corriente con voltaje mínimo de arranque.
- Con K1 abierto la tierra de la placa flota respecto al lazo: los divisores de
  4.7 MΩ dejan LAZO+ en +V/2 y LAZO− en −V/2. En 4 HILOS, LAZO− queda en tierra.
- ADS1115: AIN0−AIN1 = I·R23, AIN2−AIN3 = (V(LAZO−) − V(LAZO+))/divisor, con ganancia,
  offset, ruido de ±2 cuentas (repetible) y saturación del PGA (±0.256 V = 25.6 mA).
- No modela (queda para la Ruta B): el tiempo de operación del relevador, la
  temperatura de Q1, ni que el ADS1115 real necesita sus entradas entre GND y VDD.

## Canal HART en modo bytes (S2)

- 11 bits por carácter a 1200 bps = 9.17 ms; 2 bits de portadora antes y 1 después.
- Un receptor detecta la portadora 2.5 ms después de que empieza y la suelta 1 ms después
  de que termina. Todos oyen todo, incluido quien transmite (el eco propio).
- Si dos transmisiones se enciman se cuenta un **choque** (`sim bus`) y los bytes
  encimados llegan con error de marco.
- Turno entre maestros (`config.h`): tras una respuesta al otro maestro, o un burst con
  nuestro bit, tenemos el turno dentro de RT2 (74 ms); tras una respuesta a nosotros
  dejamos pasar RT2 + 10 ms; sin turno, silencio de RT1 (376 ms el secundario, 303 ms el
  primario, que por eso siempre gana). El DCS simulado sigue las mismas reglas desde el
  lado del primario, con código propio (no comparte nada con `app::HartMaster`).
- Un equipo en burst manda su trama tras RT2 de silencio y alterna el bit de maestro.

## Canal HART en modo analógico (S2b)

- El lazo se sintetiza a 384 kHz con los modelos de `tests/sim_channel.h` (los mismos que
  validan el demodulador en las pruebas del núcleo).
- Equipos y DCS: FSK de fase continua; amplitud = su corriente HART (1 mApp) × la impedancia
  del modo, de `resultados.txt`: 290 Ω en ALIMENTAR, 247 Ω en LAZO y 4 HILOS.
- Nuestro TX: el mismo `FskTx` del ESP32 a 38.4 kHz (`HART_DAC_CENTER`, `HART_DAC_AMPLITUDE`),
  retenido entre muestras, Sallen-Key de 2 polos a 4.95 kHz y la ganancia TXA→bornes del modo
  (0.443 ALIMENTAR, 0.348 LAZO, 0.411 4 HILOS, 0.375 sobre 250 Ω). Con 250 Ω, `tone 1200`
  da ≈ 425 mVpp en bornes (el 0.41–0.45 Vpp de CLAUDE.md).
- Se suman hum y ruido, pasa por el front-end (pasa-banda 480 Hz–4 kHz, ganancia ≈ 3), se
  muestrea como el ADC de 12 bits (atenuación 12 dB, ruido, error de reloj) y lo demodula el
  mismo `FskRx`. El eco propio, la portadora, `level` y `cap` salen de ahí, no de un modelo ideal.
- Los equipos y el DCS siguen recibiendo los bytes por el bus: se supone que sus módems son
  buenos; lo que se prueba es nuestro receptor y, con `selftest`, nuestro modulador.

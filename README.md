# Comunicador HART DIY v2 "todo en uno" (ESP32, sin módem HART)

[![CI](https://github.com/manuel836/HART-prueba-/actions/workflows/ci.yml/badge.svg)](https://github.com/manuel836/HART-prueba-/actions/workflows/ci.yml)
[![Licencia: MIT](https://img.shields.io/badge/licencia-MIT-blue.svg)](LICENSE)
![Hardware: sin probar](https://img.shields.io/badge/hardware-sin%20probar-orange.svg)

> **In English:** a DIY HART communicator for 4-20 mA transmitters built around an
> ESP32 DevKit, with no commercial HART modem: the Bell 202 FSK modem runs in software
> (ADC to receive, DAC to transmit). One single-sided home-etched board also powers
> the transmitter from a USB power bank (5 V → 24 V boost, current limit, built-in
> 250 Ω HART resistor), measures loop mA and terminal voltage, and can sit in parallel
> with a live DCS/PLC loop. Reading works over Wi-Fi from a phone; writing is guarded by
> a hardware switch and a two-step confirmation. Docs and code comments are in Spanish.
> Status: firmware core verified in PC tests and SPICE; hardware not built yet.

Lee y, cuando lo necesites, **escribe** transmisores 4-20 mA con HART (HART 5/6/7)
usando un **ESP32 DevKit V1** y una sola baquelita de una cara hecha en casa. El módem
Bell 202 se hace **por software** en el ESP32 (ADC para recibir, DAC para transmitir).

La misma placa, sin resistencias externas:

- **ALIMENTAR**: alimenta el transmisor con un **power bank** (5 V → 24 V con un MT3608)
  y trae la resistencia HART de 250 Ω integrada; mide mA y voltaje en bornes.
- **FUENTE EXT**: igual, pero con tu fuente de 24 V por la bornera J3.
- **LAZO**: se conecta en paralelo a un lazo vivo (DCS/PLC) con el relevador en reposo;
  si detecta voltaje en bornes se niega a alimentar.
- **4 HILOS**: transmisor con salida activa (JP2).

Costo aproximado: **~700 MXN** con todo y ESP32 (ver la BOM).

**Pruébalo en el teléfono, sin armar nada:** [demo en el navegador](https://manuel836.github.io/HART-prueba-/)
(la misma página que sirve el ESP32, con la placa y transmisores HART simulados; arriba eliges
el escenario: banco, lazo vivo, multidrop, 4 hilos…). Todo corre en tu navegador.

![Montaje de la placa (vista del lado de componentes)](hardware/pcb_montaje.png)

## Qué hay en este repositorio

| Carpeta | Contenido |
|---|---|
| `hardware/planos_hart_diy_v2.pdf` | **Planos**: esquemático (2 hojas), PCB 1:1 para planchado, montaje, conexiones de los 4 modos, BOM |
| `hardware/` | SVG/PNG de cada lámina, `BOM.csv`, `pcb_ruteada.json`, `scripts/` que generan todo, `sim/` (ngspice) |
| `firmware/hart_diy/` | Sketch de Arduino. `src/hart/` = núcleo del módem, protocolo, escritura con candados, ajuste 4-20 mA y alimentación de lazo (verificado en PC); `src/hal/` = interfaces de hardware; `src/app/` = aplicación portable (medición, relevador, CLI) |
| `tests/` | Pruebas en PC del núcleo y de la aplicación con canal y transmisor simulados (`make test`) |
| `sim/` | **Placa virtual**: la misma aplicación sobre un modelo eléctrico de la placa, con escenarios y guiones de aceptación (`make -C sim test`, ver [`sim/LEEME.md`](sim/LEEME.md)) |
| `tools/` | Decodificador de capturas, simulador y análisis en Python, simulación del front-end |
| `docs/` | Plan por fases, prompts para Claude Code, simulación (placa virtual), guía de compras y armado, hardware, protocolo, seguridad |
| `CLAUDE.md` | Contexto del proyecto para Claude Code (reglas de seguridad incluidas) |

## Inicio rápido

1. **Sin ninguna pieza (Ruta A)**: abre este repositorio en Claude Code (en la web,
   incluso desde el teléfono, o en tu PC con
   `git clone https://github.com/manuel836/HART-prueba-.git`) y pega el *prompt
   inicial* de [`docs/PROMPTS.md`](docs/PROMPTS.md). Todo se desarrolla y se prueba en
   la placa virtual.
2. **Compra los materiales** con la lista de [`docs/guia_fisica.md`](docs/guia_fisica.md)
   (componentes, herramienta y consumibles).
3. **Fabrica la placa**: imprime la página 4 de `hardware/planos_hart_diy_v2.pdf` en
   fotocopia láser al 100 % sobre baquelita de 15 × 15 cm, plánchala y grábala. Arma con
   la página 5 y `docs/hardware.md` (ajusta el MT3608 a 24.0 V antes de soldarlo).
4. **Ruta B**: con los prompts de `docs/PROMPTS.md`: ESP32 solo, puesta en marcha,
   primer transmisor y calibración. Prueba siempre primero en banco (modo ALIMENTAR).

## Qué está verificado y qué no

- ✅ Núcleo del firmware: **150 verificaciones** en PC (`cd tests && make test`):
  demodulador con 13 condiciones de canal (120 mVpp, hum, ±2 % de reloj, ruido, cable
  largo), transacciones completas maestro↔transmisor simulado, constructores y códigos de
  respuesta de escritura, candados de escritura, ajuste 4-20 mA asistido contra un DAC
  simulado con error, y enclavamientos de la alimentación de lazo.
- ✅ Escritura con candados (S5a): desde la página ("Escribir en el equipo") y por la CLI
  (`wr` → `confirmar <código>`) se escriben TAG, descriptor, fecha, mensaje, TAG largo,
  ensamble, rango, unidades, amortiguamiento, función, cero y LRV/URV = proceso.
  - Cada escritura muestra antes → después y el riesgo, y pide confirmación antes de 30 s.
  - Después se relee y se muestra lo que quedó en el equipo.
  - No sale nada con el DIP ESCRITURA apagado, sin identificar el equipo, si está
    protegido, con un código vencido o de otro equipo, ni en un lazo vivo sin confirmar
    "lazo en manual / bypass". En la simulación lo comprueba el propio transmisor, que
    cuenta las escrituras que le llegan.
- ✅ Drivers del ESP32 (S6, compilados): el sketch arma la **misma** aplicación que la placa
  virtual. Se compila en el CI: 91 % de la flash y 16 % de la RAM estática. Detalle, revisión
  contra las reglas y qué comprobar en H1 en `docs/firmware_esp32.md`.
  - **Recepción:** el ADC continuo de IDF en el core 1, con la tasa real medida al arrancar.
  - **Transmisión:** el TX por GPTimer + ISR en IRAM al DAC.
  - **Resto:** el ADS1115 por I2C, NVS, el WiFi con la página y el ajuste 4-20 mA en una tarea
    de FreeRTOS.
- ✅ Salida 4-20 mA y modo experto (S5b):
  - **Corriente fija** (`wr 0 corriente 12`): una barra roja en la página para salir. La placa
    sale sola al cerrar u ocultar la página, al perder la conexión o tras 5 min sin uso.
  - **Prueba de lazo** y **ajuste 4-20 mA** (cmd 45/46): miden con la placa o con tu
    multímetro (la placa te pide cada lectura). Con la placa calibrada, el ajuste deja 4.000
    y 20.000 mA ± 0.002 mA. El equipo sale de corriente fija al terminar, y también si se
    interrumpe a la mitad.
  - **Modo experto**: dirección de sondeo, reinicio y comandos del fabricante en hexadecimal.
- ✅ Ajustes y calibración (S4): `set` y la sección "Ajustes" de la página guardan en NVS
  (en la PC, en el archivo de `--kv`):
  - la amplitud de TX, el centro del DAC y los umbrales de portadora;
  - maestro primario o secundario;
  - el WiFi de la placa (la clave nunca se muestra).

  Se aplican al momento. En el canal analógico se comprueba que de verdad cambian el lazo:
  `tx_amp` 46 → 60 lleva el tono de 425 a 552 mVpp, y un umbral alto deja de oír a un
  transmisor débil.

  La página también trae:
  - la calibración de 2 puntos: tras calibrar, ±0.001 mA a 4, 12 y 20 mA;
  - el nivel de la señal en mVpp;
  - la bitácora descargable con la hora del teléfono;
  - el barrido 0..63, que ahora tarda 37 s en vez de ~100: una dirección callada se intenta una vez.

  Los ajustes sobreviven a reiniciar `placa_virtual`; `make -C sim persistencia` lo prueba
  con dos procesos.
- ✅ Interfaz web y API (S3): la página del teléfono (modo oscuro, letras y botones grandes,
  ~50 KB sin CDNs) y una API JSON portable, la misma para el ESP32 y la placa virtual. Desde
  la página se cambia de modo con el enclavamiento visible, se escanea, se ve la PV en vivo
  (~2.1 veces/s) con la barra 4-20 mA y una gráfica de 2 min, se escucha el lazo y se
  exporta el inventario a JSON y CSV. 115 pruebas de la API en PC, 79 en
  `sim/pruebas/s3_api.txt` y una prueba HTTP real en el CI. Para probarla en tu PC:
  `make -C sim && sim/placa_virtual --escenario banco_hart7 --web 8080` y abre
  `http://localhost:8080` (o `http://<IP-de-tu-PC>:8080` en el teléfono, en la misma red WiFi).
- ✅ Canal HART analógico (S2b): el mismo `FskTx`/`FskRx` del ESP32 sobre el lazo simulado con el
  front-end y el ADC; `ruido_alto` (150 mVpp, hum, ruido, reloj +1.5 %) con 1000 transacciones al
  100 %, `selftest` 100/100, `fs`, `level`, `tone` y capturas `cap 1` que decodifican
  `tools/hart_decode` y `tools/analyze_capture.py` (`sim/pruebas/s2_ruido.txt`).
- ✅ Maestro HART (S2a, modo bytes): escuchar antes de hablar y turno con el DCS (0 choques),
  reintentos, eco, preámbulos, burst, multidrop y HART 5/6/7; `scan`, `info`, `pv`, `status`,
  `raw` (solo lecturas), `sniff` y 1000 transacciones sin fallas (`sim/pruebas/s2_maestro.txt`).
- ✅ Placa virtual (S1): medición con el ADS1115 simulado con errores, calibración de 2
  puntos, relevador K1 y todos los enclavamientos (lazo vivo, 4 hilos, corto, ADS1115
  caído, ARMAR 24V en OFF, apagado automático) en `sim/pruebas/s1_enclavamientos.txt`.
- ✅ Etapa de 24 V y ruta HART completa simuladas con ngspice (`hardware/sim/`): voltaje
  en bornes a 4–20 mA, límite en corto (~31 mA), rechazo del rizo del elevador, y
  carga/señal HART en los modos LAZO, ALIMENTAR y 4 HILOS.
- ✅ PCB: conectividad comprobada contra el netlist, DRC geométrico sin violaciones,
  plano de tierra sin islas, escala 1:1.
- ⏳ Pendiente en hardware real (lo hace Claude Code contigo): drivers ADC/DAC/ADS1115
  del ESP32, el servidor web del ESP32 (WiFi) y pruebas con transmisores reales. El hardware v2 no se ha
  armado todavía: sigue la puesta en marcha paso a paso de `docs/hardware.md`.

## Estado y siguientes pasos

El desarrollo sigue las fases de [`docs/PLAN.md`](docs/PLAN.md) y se hace con
[Claude Code](https://claude.com/claude-code) (`CLAUDE.md` tiene el contexto, las reglas y
el flujo). Cada push y cada *pull request* corre el CI: las pruebas en PC y la
compilación real del sketch para ESP32.

Se trabaja **simulación primero**: todo el firmware se desarrolla y se prueba en la PC
contra una placa virtual ([`docs/simulacion.md`](docs/simulacion.md)), sin ninguna
pieza. Después se arma el hardware ([`docs/guia_fisica.md`](docs/guia_fisica.md)).

| Ruta A: simulación | Estado |
|---|---|
| S0. Núcleo del módem, protocolo, escritura con candados, alimentación de lazo (probado en PC) | ✅ |
| S1. Interfaces de hardware y placa virtual: medición, relevador, enclavamientos | ✅ |
| S2. Canal HART virtual (modo bytes y analógico) y maestro HART | ✅ |
| S3. Interfaz web y API | ✅ |
| S4. Ajustes y calibración | ✅ |
| S5. Escritura, prueba de lazo y ajuste 4-20 mA | ✅ |
| S6. Drivers del ESP32 (compilados) | ✅ |
| S7. [Demo en el navegador](https://manuel836.github.io/HART-prueba-/) (WebAssembly, GitHub Pages) | ✅ |

| Ruta B: hardware | Estado |
|---|---|
| H0–H2. Compras, ESP32 solo, fabricar y armar la placa | ⏳ |
| H3–H5. Puesta en marcha, primer transmisor, calibración y escritura reales | ⏳ |

¿Armaste la placa o probaste con algún transmisor? Abre un *issue* con la plantilla
"Reporte de prueba o problema": es la ayuda más valiosa ahora. Para contribuir con
código, lee [`CONTRIBUTING.md`](CONTRIBUTING.md).

## Alternativas consideradas

| Opción | Costo | Por qué no (o cuándo sí) |
|---|---|---|
| **Módem por software en ESP32 (este)** | ~700 MXN todo en uno | Portátil, WiFi al teléfono, fuente y resistencia integradas |
| Chip módem (AD5700-1, DS8500) | ~US$5–8 + placa | QFN difícil de soldar; útil si quieres cumplimiento formal |
| Módem HART USB comercial | ~US$170–320 genérico, US$450+ de marca | Lo que se quería evitar; además necesita fuente y resistencia aparte |

## Seguridad

Lee [`docs/seguridad.md`](docs/seguridad.md). Resumen: herramienta no certificada; nunca en áreas
clasificadas; en planta solo con permiso, en modo LAZO con ARMAR 24V apagado y
empezando en modo escucha; la escritura tiene un interruptor físico y confirmación en
2 pasos.

## Licencia

[MIT](LICENSE): puedes usar, modificar y compartir el código, los planos y la
documentación, incluso con fines comerciales, conservando el aviso de copyright. Se
entrega **sin garantía de ningún tipo**: tú eres responsable de cómo y dónde lo usas.

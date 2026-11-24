# Comunicador HART DIY v2 "todo en uno" (ESP32, sin módem HART)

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

## Qué hay en este paquete

| Carpeta | Contenido |
|---|---|
| `hardware/planos_hart_diy_v2.pdf` | **Planos**: esquemático (2 hojas), PCB 1:1 para planchado, montaje, conexiones de los 4 modos, BOM |
| `hardware/` | SVG/PNG de cada lámina, `BOM.csv`, `pcb_ruteada.json`, `scripts/` que generan todo, `sim/` (ngspice) |
| `firmware/hart_diy/` | Sketch de Arduino. `src/hart/` = núcleo del módem, protocolo, escritura con candados, ajuste 4-20 mA y alimentación de lazo (verificado en PC) |
| `tests/` | Pruebas en PC del núcleo con canal y transmisor simulados (`make test`) |
| `tools/` | Decodificador de capturas, simulador y análisis en Python, simulación del front-end |
| `docs/` | Plan por fases, prompts para Claude Code, hardware, protocolo, seguridad |
| `CLAUDE.md` | Contexto del proyecto para Claude Code (reglas de seguridad incluidas) |

## Inicio rápido

1. **Fabrica la placa**: imprime la página 4 de `hardware/planos_hart_diy_v2.pdf` en
   láser (o fotocopia láser) al 100 % sobre baquelita de 15 × 15 cm, plánchala y
   grábala. Arma con la página 5 y `docs/hardware.md` (ajusta el MT3608 a 24.0 V antes
   de soldarlo).
2. **Abre Claude Code** en esta carpeta (`claude`) y pega el *prompt inicial* de
   `docs/PROMPTS.md`. Instalará lo que falte, correrá las pruebas y subirá el firmware
   de la Fase 0 a tu ESP32.
3. Sigue las fases de `docs/PLAN.md`: drivers HART → medición y relevador → maestro
   HART → interfaz web → calibración → escritura con candados. Prueba siempre primero en
   banco (modo ALIMENTAR).

## Qué está verificado y qué no

- ✅ Núcleo del firmware: **136 verificaciones** en PC (`cd tests && make test`):
  demodulador con 13 condiciones de canal (120 mVpp, hum, ±2 % de reloj, ruido, cable
  largo), transacciones completas maestro↔transmisor simulado, constructores y códigos de
  respuesta de escritura, candados de escritura, ajuste 4-20 mA asistido contra un DAC
  simulado con error, y enclavamientos de la alimentación de lazo.
- ✅ Etapa de 24 V y ruta HART completa simuladas con ngspice (`hardware/sim/`): voltaje
  en bornes a 4–20 mA, límite en corto (~31 mA), rechazo del rizo del elevador, y
  carga/señal HART en los modos LAZO, ALIMENTAR y 4 HILOS.
- ✅ PCB: conectividad comprobada contra el netlist, DRC geométrico sin violaciones,
  plano de tierra sin islas, escala 1:1.
- ⏳ Pendiente en hardware real (lo hace Claude Code contigo): drivers ADC/DAC/ADS1115
  del ESP32, interfaz web y pruebas con transmisores reales. El hardware v2 no se ha
  armado todavía: sigue la puesta en marcha paso a paso de `docs/hardware.md`.

## Alternativas consideradas

| Opción | Costo | Por qué no (o cuándo sí) |
|---|---|---|
| **Módem por software en ESP32 (este)** | ~700 MXN todo en uno | Portátil, WiFi al teléfono, fuente y resistencia integradas |
| Chip módem (AD5700-1, DS8500) | ~US$5–8 + placa | QFN difícil de soldar; útil si quieres cumplimiento formal |
| Módem HART USB comercial | ~US$170–320 genérico, US$450+ de marca | Lo que se quería evitar; además necesita fuente y resistencia aparte |

## Seguridad

Lee `docs/seguridad.md`. Resumen: herramienta no certificada; nunca en áreas
clasificadas; en planta solo con permiso, en modo LAZO con ARMAR 24V apagado y
empezando en modo escucha; la escritura tiene un interruptor físico y confirmación en
2 pasos.

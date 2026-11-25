# Placa virtual (Ruta A)

`placa_virtual` corre en la PC la **misma** aplicación que correrá el ESP32
(`firmware/hart_diy/src/app/`), conectada a un modelo eléctrico de la placa v2 en lugar
del hardware. Diseño completo en [`docs/simulacion.md`](../docs/simulacion.md).

```
firmware/hart_diy/src/hal/   interfaces (BoardIO, MeasIO, Clock, KvStore, Console, HartPhy)
firmware/hart_diy/src/app/   App: Meas, BoardLoopPowerIO, WriteSwitch, Cli, ajustes
sim/hal_sim.h, kv_archivo    las interfaces implementadas en la PC
sim/modelo_placa.*           modelo eléctrico (valores de SPICE) + ADS1115 virtual con errores
sim/placa_virtual.cpp        programa: CLI interactiva y ejecutor de guiones
sim/escenarios/*.json        qué hay conectado en bornes, puentes e interruptores
sim/pruebas/*.txt            guiones de aceptación (uno por fase)
```

## Compilar y correr

Linux, macOS, WSL o Windows con g++ (WinLibs/MSYS2):

```
make -C sim                                  # compila sim/placa_virtual
make -C sim test                             # corre todos los guiones de sim/pruebas/
sim/placa_virtual --escenario banco_hart7    # CLI interactiva en tiempo real
sim/placa_virtual --escenario banco_hart7 --kv ajustes.json   # guarda la calibración en un archivo
sim/placa_virtual --script sim/pruebas/s1_enclavamientos.txt -v   # un guion, mostrando toda la salida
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

Flujo de `cal ma` en el banco (igual en el ESP32): fija el transmisor en 4 mA (en la
placa virtual: `sim tx 4`), `cal ma 4.000 20.000`, espera el mensaje del punto 1, lleva
el transmisor a 20 mA (`sim tx 20`), `cal sig`. Si los puntos quedan muy juntos o la
ganancia sale fuera de 0.5–1.5, no se guarda y se explica por qué.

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

## Escenarios

| Escenario | Qué hay en bornes |
|---|---|
| `sin_nada` | nada; JP1 puesto, ARMAR en ON |
| `banco_hart7` | transmisor de 2 hilos a 12 mA (arranque 10.5 V), modo ALIMENTAR con power bank |
| `lazo_vivo` | lazo del DCS de 24 V + 250 Ω con el transmisor a 12 mA; ARMAR en ON **a propósito** |
| `cuatro_hilos` | salida activa de 4 hilos a 4 mA con JP2 puesto; ARMAR en ON a propósito |
| `fallas` | como `banco_hart7`, para inyectar fallas con `sim falla ...` |

Claves del JSON: `carga` (`nada`, `tx2`, `tx4`, `lazo_vivo`), `tx_ma`, `tx_vmin`,
`tx4_vmax`, `dcs_v`, `dcs_ohm`, `jp1`, `jp2`, `dip_armar`, `dip_escritura`,
`fuente_ext_v`, `usb`, `semilla` y, opcional, `placa` con los errores de la placa:
`shunt_ohm`, `divisor`, `ads_gan_ma`, `ads_off_ma`, `ads_gan_v`, `ads_off_v`, `ads_ruido`.

## Guiones (`pruebas/*.txt`)

```
# comentario
== título de la sección
> comando                 ejecuta (de la placa o "sim ...") y guarda su salida
? regex                   alguna línea de esa salida debe coincidir
! regex                   ninguna línea debe coincidir
?num regex min max        el primer grupo de la regex debe quedar en [min, max]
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

# Prompts para Claude Code (simulación primero)

## Dónde trabajar

- **Ruta A, ahora (sin ninguna pieza)**: Claude Code en la web con este repositorio de
  GitHub (claude.ai/code). Funciona desde el teléfono o la PC sin instalar nada: Claude
  Code trabaja en la nube, corre las pruebas y abre un *pull request* (PR) por fase. Tú
  lo revisas y lo unes desde la app de GitHub.
- **Ruta B, cuando tengas los materiales**: Claude Code en tu PC (Windows), porque el
  ESP32 se programa por USB. Clona el repositorio en la PC
  (`git clone https://github.com/manuel836/hart-diy-esp32.git`), abre una terminal en la
  carpeta y ejecuta `claude`.

Consejos: una fase por sesión; pide el plan antes de cambios grandes ("primero dime qué
vas a hacer"); no unas un PR con el CI en rojo.

---

# Ruta A: simulación

## Prompt inicial (S0)

```
Lee CLAUDE.md, docs/PLAN.md y docs/simulacion.md completos. Trabajamos en la Ruta A
(simulación): todavía NO tengo ninguna pieza (ni ESP32, ni placa, ni transmisor). No me
pidas conectar nada, ni puertos COM, ni subir firmware.

Fase S0:
1) Revisa el entorno y dime qué falta antes de instalarlo: g++/make, Python 3 con
   numpy/scipy/matplotlib y arduino-cli con el core esp32:esp32 3.x (solo para compilar).
2) Corre make -C tests test (136 OK y el sketch_check) y compila firmware/hart_diy para
   esp32:esp32:esp32 sin subirlo. Si en este entorno no se puede descargar el core del
   ESP32, dímelo y apóyate en el job "Compila para ESP32" del CI de GitHub.
3) Dime si el CI de GitHub está en verde.

No cambies nada de src/hart/. Al final: resumen corto y tu plan para la fase S1
(archivos que vas a crear y por qué).
```

## S1 — Interfaces de hardware y placa virtual

```
Fase S1 de docs/PLAN.md, siguiendo docs/simulacion.md (§1 y §3). Crea las interfaces de
src/hal/, el LoopPowerIO de src/app/ encima de ellas y la placa virtual en sim/ con el
modelo eléctrico del lazo, el ADS1115 con errores y los interruptores y puentes. El
programa sim/placa_virtual debe tener la CLI con meas, power on|off, cal ma|v, help y
los comandos sim ... Usa hart::LoopPower SIN cambiar su lógica.

Escribe los escenarios sin_nada, banco_hart7, lazo_vivo, cuatro_hilos y fallas, y el
guion sim/pruebas/s1_enclavamientos.txt con TODOS los criterios de aceptación de S1.
Agrega make -C sim test al CI.

Antes de programar, muéstrame el plan (interfaces con sus métodos y archivos). Trabaja
en una rama, abre un PR y pon en la descripción la salida de las pruebas y del guion.
```

## S2 — Canal HART virtual y maestro HART

```
Fase S2 de docs/PLAN.md (docs/simulacion.md §3.2 y §3.3). Mueve tests/sim_device.h a
sim/devices/ (que tests/ lo siga usando) y extiéndelo: varios equipos, burst, HART 5/6/7,
protegido, bloqueo local, ocupado, sin respuesta, PV que cambia y un maestro primario de
DCS. Implementa el HartPhy virtual en modo bytes y en modo analógico (reutiliza
tests/sim_channel.h y el mismo FskRx/FskTx), y HartMaster portable en src/app/ con sus
pruebas unitarias. CLI: scan, info, pv, status, sniff, stats, raw (solo lecturas) y,
en modo analógico, fs, level, cap, tone y selftest.

Guiones de aceptación: s2_maestro.txt (banco_hart7, multidrop, burst, errores) y
s2_ruido.txt (ruido_alto, 1000 transacciones, porcentaje de éxito). Verifica que una
captura de cap 1 se decodifica con tools/analyze_capture.py.
Plan primero; luego rama y PR con la evidencia.
```

## S3 — Interfaz web y API

```
Fase S3 de docs/PLAN.md. Primero muéstrame un boceto en texto de la pantalla principal
para teléfono (letras grandes, alto contraste, botones grandes, modo oscuro).
Después: Api portable en src/app/, página única en web/ (sin CDNs, < 80 KB) convertida
a src/app/ui_page.h con un script, y placa_virtual --web 8080 con cpp-httplib.
Selector de modo LAZO/ALIMENTAR con el estado real del relevador y los textos de
loop_event_text(), mA y V en vivo, escaneo, tarjeta del equipo, PV, gráfica, escucha,
exportación JSON/CSV para inventario, aviso de áreas clasificadas e indicador del DIP
ESCRITURA. Pruebas de la API en el CI. Si el entorno lo permite, pon en el PR capturas
de la página tomadas con un navegador sin pantalla, y dime cómo abrirla desde mi
teléfono si corro la placa virtual en mi PC.
```

## S4 — Ajustes y calibración

```
Fase S4 de docs/PLAN.md: Settings en KvStore (archivo JSON en la PC), calibración de
2 puntos de mA y V contra el ADS1115 virtual con error, nivel de portadora en mVpp,
bitácora descargable y barrido multidrop 0..63. Cada función con su comando de CLI, su
sección en la web y su guion de prueba (s4_ajustes.txt). Plan primero; rama y PR.
```

## S5 — Escritura con candados, prueba de lazo y ajuste 4-20 mA

```
Fase S5 de docs/PLAN.md. Usa SOLO lo que ya existe y está probado en src/hart/
(hart_write, hart_write_guard, hart_trim): no cambies su lógica ni relajes ningún
candado. Toda escritura: prepare -> confirmación con antes/después -> commit con token
-> verificar eco -> releer -> bitácora, en la CLI y en la web.

Orden: (1) TAG/descriptor/fecha/mensaje, (2) rango, unidades y amortiguamiento,
(3) prueba de lazo y ajuste 4-20 mA con la medición de la placa virtual, (4) modo
experto, (5) FixedCurrentWatchdog con salida automática al cerrar la página o perder
la conexión. Guion s5_escritura.txt con cada candado (DIP en OFF, sin identificar,
protegido, token vencido o de otro equipo, lazo_vivo sin la casilla de bypass) y el
ajuste 4-20 mA interrumpido a la mitad. Plan primero; rama y PR.
```

## S6 — Drivers del ESP32 (solo compilación)

```
Fase S6 de docs/PLAN.md: escribe los drivers del ESP32 (hart_phy_esp32, meas_ads1115,
board_esp32, web_esp32, kv_nvs) siguiendo CLAUDE.md §6 al pie de la letra, y haz que
hart_diy.ino arme la misma App que la placa virtual. No hay ESP32 para probarlos: deja
en src/ las partes portables (lectura de los bloques DMA TYPE1, cálculo de la tasa real,
registros del ADS1115) con prueba en PC. El CI debe compilar; pon en el PR el reporte de
flash y RAM y una revisión punto por punto contra CLAUDE.md §2 y §6.
```

## S7 — Demo en el navegador (opcional)

```
Fase S7 de docs/PLAN.md: compila la App y la placa virtual a WebAssembly con
Emscripten y publícala con GitHub Pages desde el CI. En modo demo la página llama a
Module.api() en lugar de fetch(). Debe abrir en Safari del iPhone y dejar elegir el
escenario. Si el repositorio todavía no es público, avísame qué tengo que activar.
```

## Cierre de la Ruta A

```
Revisa docs/PLAN.md y dime qué criterios de la Ruta A se cumplen, con evidencia (PR,
guiones, CI). Haz una lista de lo que queda por comprobar en hardware (Ruta B) y de
cualquier diferencia entre el modelo de la placa virtual y el diseño de hardware/.
```

---

# Ruta B: hardware

## Transición: ya tengo los materiales

```
Ya tengo los materiales de docs/guia_fisica.md. Pasamos a la Ruta B de docs/PLAN.md.
Revisa conmigo la lista de compras contra lo que tengo (te la dicto) y luego vamos a H1:
dime exactamente qué instalar en mi PC con Windows para programar el ESP32 por USB y
cómo encontrar el puerto COM. Estoy trabajando en mi PC.
```

## H1 — ESP32 solo

```
Fase H1 de docs/PLAN.md. El ESP32 está conectado por USB en COM<N>, fuera de la placa.
Compila y sube firmware/hart_diy, abre el monitor serie y muéstrame la salida. Luego
dime cómo entrar a la web del ESP32 desde mi teléfono. Compara todo con lo que hacía la
placa virtual.
```

## H2 y H3 — Placa armada y puesta en marcha

```
Fase H3 de docs/PLAN.md. Ya fabriqué y armé la placa (docs/hardware.md §4 y §5).
Guíame paso a paso con la puesta en marcha de docs/hardware.md §6 y después con las
pruebas de H3. En cada paso dime qué conectar y qué debo medir o ver; yo te digo qué
marcó mi multímetro. Si algo no coincide con su gemelo de S1/S2, propón la causa en el
hardware antes de tocar el código.
```

## H4 — Primer transmisor real

```
Fase H4 de docs/PLAN.md. Tengo en el banco el transmisor <MARCA/MODELO>, alimentado por
la placa en modo ALIMENTAR. Guíame con scan, info, pv y las 200 transacciones, y luego
con la web en mi iPhone. Compara lo que lea info con la placa de datos del equipo.
```

## H5 — Calibración y escritura reales

```
Fase H5 de docs/PLAN.md, en banco con el transmisor de pruebas <MARCA/MODELO> y un
multímetro patrón en serie. Primero cal ma y cal v. Antes de la primera escritura real
pregúntame y confirma que el equipo es de pruebas. Luego TAG/descriptor, rango y
amortiguamiento (releyendo cada uno), prueba de lazo y ajuste 4-20 mA.
```

---

# Prompts de depuración

## En simulación

**Un guion de escenario falla**
```
El guion sim/pruebas/<archivo> falla en "<línea>". Dime si el error está en la lógica
(src/app o src/hart), en el modelo de la placa virtual o en el guion mismo. Si es el
modelo, compáralo contra hardware/sim/resultados.txt. No cambies src/hart/ sin una
prueba unitaria que falle primero.
```

**El CI falla al compilar para ESP32**
```
El job "Compila para ESP32" del CI falla. Lee el log, dime la causa (API del core 3.x,
macro de Arduino como OUTPUT, include que falta) y corrígela. Que make -C tests test y
make -C sim test sigan en verde.
```

**No puedo abrir la web de la placa virtual en mi teléfono**
```
Corro sim/placa_virtual --web 8080 en mi PC y el teléfono no abre la página. Dime cómo
ver la IP de la PC, qué regla del firewall de Windows abrir y cómo probar desde la
misma PC con localhost.
```

## En hardware

**No hay respuesta del transmisor**
```
scan no encuentra el equipo. Revisa en este orden y dime qué observas en cada paso:
(1) meas: ¿circula corriente (modo ALIMENTAR) o hay voltaje en bornes (modo LAZO)?
(2) level con el transmisor conectado: ¿hay portadora cuando transmitimos?
(3) selftest con la placa conectada al lazo: ¿el eco se decodifica?
(4) cap 2 mientras corre scan, analizada con analyze_capture.py: ¿se ve la respuesta?
(5) Preámbulos (prueba 20), maestro primario vs secundario, dirección de sondeo.
No cambies el DSP sin una prueba que lo justifique.
```

**El modo ALIMENTAR no enciende o se apaga solo**
```
power on falla con "<mensaje>". Con base en loop_event_text() y meas, revisa: DIP
ARMAR 24V, puente BOOST (JP1), voltaje del elevador en TP6 (debe ser ~23.7 V), LED1,
continuidad del relevador (en reposo COM-NA abierto) y si hay voltaje externo en
bornes. Dime qué medir con el multímetro en cada punto.
```

**Llegan bytes con error de paridad/framing**
```
stats muestra muchos bytes con error. Haz una captura durante una respuesta del
equipo y compárala con tools/hart_decode y analyze_capture.py: tasa real del ADC (fs),
amplitud, recorte, hum de 60 Hz, ruido del WiFi o del elevador (prueba quitando JP1 y
usando FUENTE EXT). Propón la causa con evidencia antes de cambiar código.
```

**El DCS/PLC marca alarma o la señal 4-20 mA se mueve al conectar (modo LAZO)**
```
Al conectar la placa al lazo la lectura analógica brinca. Revisa: que K1 esté en
reposo (LED1 apagado) y JP2 quitado, escalón al cerrar el switch (centro del DAC vs
VREF), carga en reposo, y tierra compartida por USB (¿laptop con cargador?). Dame
mediciones para confirmar cada hipótesis.
```

**Una escritura falla**
```
La escritura del cmd <N> regresó "<texto>". Explícame qué significa ese código para
ese comando (write_rc_text y el manual del equipo), si el equipo cambió algo (relee) y
qué debo revisar en el transmisor (protección contra escritura, bloqueo local, rango
del sensor). No reintentes escrituras automáticamente.
```

**Error de comunicación reportado por el equipo (bit 7 del primer byte de estado)**
```
El equipo responde con error de comunicación <bits>: recibió mal NUESTRA trama.
Revisa la amplitud de TX (mVpp en el lazo), la forma de onda con tone 1200/2200
(osciloscopio en TP2), los preámbulos y el bit de paridad del modulador.
```

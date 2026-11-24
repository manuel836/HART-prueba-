# Prompts para trabajar con Claude Code (v2 "todo en uno")

## Cómo arrancar

1. Clona el repositorio, por ejemplo en `C:\proyectos`:
   `git clone https://github.com/manuel836/hart-diy-esp32.git`
2. Abre una terminal en la carpeta `hart-diy-esp32` y ejecuta `claude`.
3. Claude Code lee `CLAUDE.md` automáticamente. Pega el **prompt inicial**.
4. Conecta el ESP32 por USB (fuera de la placa para la Fase 0) y ten a la mano el
   número de puerto COM (Administrador de dispositivos → Puertos).

Consejo: pide un plan antes de cambios grandes ("primero dime qué vas a hacer") y
revisa los diffs antes de aceptar.

---

## Prompt inicial (Fase 0)

```
Lee CLAUDE.md, docs/PLAN.md y docs/hardware.md completos. Vamos a hacer la Fase 0.

1) Revisa qué tengo instalado (arduino-cli, core esp32 de Arduino 3.x, g++, Python con
   numpy/scipy/matplotlib) y dime exactamente qué falta y cómo lo vas a instalar antes
   de instalar nada.
2) Corre las pruebas del núcleo en PC (cd tests && make test) y muéstrame el resultado.
   Deben salir 136 verificaciones OK.
3) Compila firmware/hart_diy para esp32:esp32:esp32 y súbelo al puerto COM<N>.
   Abre el monitor serie a 115200 y muéstrame la salida.

No modifiques nada de firmware/hart_diy/src/hart/ en esta fase. Al final dame un
resumen corto: qué funcionó, el tiempo de DSP por muestra que reportó el ESP32 y qué
sigue.
```

## Fase 1 — Drivers HART (RX/TX, captura y autoprueba)

```
Fase 1 de docs/PLAN.md. Implementa hart_phy_esp32.{h,cpp} y la CLI serie descrita.
Restricciones (CLAUDE.md §6): ADC continuo de IDF (no analogContinuous), medir la tasa
real del ADC y pasarla al demodulador, ISR del DAC en IRAM sin float, TX_EN (GPIO33)
en bajo salvo al transmitir, GPIO19 (relevador) en bajo desde el primer instante,
rx_task en el core 1.

Antes de programar, muéstrame tu plan (archivos, tareas, prioridades, tamaños de
buffer). Después implementa, compila, sube y prueba con el ESP32 en la placa, power
bank, DIP ARMAR 24V en OFF y una resistencia de 250 Ω entre LAZO+ y LAZO−: comandos
fs, level, selftest (100 tramas) y cap 1. Guarda la captura en captures/selftest.txt
y analízala con tools/analyze_capture.py --plot captures/selftest.png.
```

## Fase 1b — Medición (ADS1115), relevador e interruptores

```
Fase 1b de docs/PLAN.md. Implementa meas_ads1115.{h,cpp} y el LoopPowerIO real
(GPIO19 + ADS1115) usando hart::LoopPower de src/hart/loop_power.h SIN modificar su
lógica. Ojo con el signo: AIN2 = LAZO−, AIN3 = LAZO+, V = −(AIN2−AIN3)·48.
Comandos de CLI: meas, power on|off, cal ma <ref1> <ref2>, cal v <ref1> <ref2>.

Primero muéstrame el plan. Luego guíame paso a paso con las pruebas de aceptación de
la fase (sin nada en bornes, con transmisor, con 24 V externos simulando lazo vivo,
transmisor de 4 hilos con JP2, corto en bornes y DIP ARMAR 24V apagado). En cada
paso dime qué conectar y qué debo ver; yo te digo qué marcó mi multímetro.
```

## Fase 2 — Maestro HART y modo escucha

```
Fase 2 de docs/PLAN.md. Primero escribe el maestro HART de forma portable en
src/hart/ (interfaz abstracta de PHY) y pruébalo en PC contra tests/sim_device.h,
incluyendo sin respuesta, checksum malo, código 64 y burst. Luego intégralo al ESP32
con scan, info, pv, status, sniff y raw (raw rechaza todo lo que is_write_command()
considere escritura).

Tengo en el banco el transmisor <MARCA/MODELO>, alimentado por la placa en modo
ALIMENTAR. Cuando esté listo dime qué conectar y qué comando correr. Compara lo que
lea info con la placa de datos del equipo.
```

## Fase 3 — Interfaz web en el teléfono

```
Fase 3 de docs/PLAN.md. WiFi AP + página web única embebida (sin CDNs) + API JSON.
Diseño para iPhone en campo: letras grandes, alto contraste, botones grandes, modo
oscuro. Selector de modo LAZO/ALIMENTAR con el estado real del relevador y los
mensajes de loop_event_text(); mA y V en bornes en vivo; aviso de áreas clasificadas;
indicador del DIP ESCRITURA. Exportación JSON/CSV para mi app de inventario con los
campos del plan. Antes de programar la página, muéstrame un boceto en texto.
```

## Fase 4 — Calidad y calibración

```
Fase 4 de docs/PLAN.md: NVS, calibración del centro del DAC, nivel de portadora en
mVpp, bitácora en LittleFS y barrido multidrop. Cada función con su comando de CLI y
su sección en la web.
```

## Fase 5 — Escritura HART con candados

```
Fase 5 de docs/PLAN.md. Ya quiero escritura. Usa SOLO lo que ya existe y está probado
en src/hart/ (hart_write, hart_write_guard, hart_trim): no cambies su lógica ni
relajes ningún candado. Toda escritura: prepare -> pantalla de confirmación con
antes/después -> commit con token -> verificar eco -> releer -> bitácora.

Orden de trabajo: (1) TAG/descriptor/fecha/mensaje, (2) rango, unidades y
amortiguamiento, (3) prueba de lazo y ajuste 4-20 mA asistido con la medición de la
placa, (4) modo experto. Al terminar cada grupo, pruébalo conmigo en el banco con el
transmisor <MARCA/MODELO> en modo ALIMENTAR. Antes de la primera escritura real
pregúntame y confirma que el equipo es de pruebas.
```

---

## Prompts de depuración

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

---

## Plan B: probar el demodulador sin la placa

```
Genera con tools/hart_sim.py una captura sintética de una respuesta HART con ruido y
hum, súbela al ESP32 por el serial (modo "replay" de la CLI) y verifica que el núcleo
en el ESP32 la decodifica igual que tools/hart_decode en la PC.
```

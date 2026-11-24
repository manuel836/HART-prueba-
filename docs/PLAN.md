# Plan de trabajo por fases (v2 "todo en uno")

Cada fase termina con evidencia (salida de pruebas, log del ESP32 o captura) y un
resumen corto. No avances de fase si los criterios de aceptación no se cumplen.
Las fases 0–4 son las de la v1 adaptadas a la placa v2; la 1b y la 5 son nuevas.

---

## Fase 0 — Entorno y núcleo (sin la placa)

**Tareas**
1. Instalar/verificar: `arduino-cli` con el core `esp32:esp32` **3.x**, g++ para las
   pruebas en PC (Windows: WinLibs o MSYS2 por `winget`, o WSL), Python 3 con
   `numpy scipy matplotlib`.
2. `cd tests && make test` → **136** verificaciones OK.
3. Compilar y subir `firmware/hart_diy` al ESP32 DevKit V1 **fuera de la placa**.
4. Monitor serie: la trama cmd 0 se decodifica en el propio ESP32 y se reporta el
   tiempo de DSP por muestra.

**Aceptación**
- Pruebas en PC: 136 OK, 0 fallas.
- En el ESP32: "Resultado: OK" y < 10 µs/muestra de DSP (presupuesto: 26 µs).

---

## Fase 1 — Drivers HART del ESP32 (RX, TX, captura, autoprueba)

**Tareas**
1. `hart_phy_esp32.{h,cpp}`:
   - RX: `adc_continuous` en GPIO34, 38 400 Hz, atenuación 12 dB, tarea en core 1
     que alimenta `FskRx` y `FrameParser`. Medir la tasa real y usarla.
   - TX: GPTimer 38 400 Hz, ISR en IRAM → `FskTx::next()` → DAC1 (GPIO25).
     Secuencia de `TX_EN` (**GPIO33**) de CLAUDE.md §6.4.
   - LED GPIO2 = portadora. **GPIO19 (relevador) en bajo desde el primer instante.**
2. CLI serie (115 200, `help`): `fs`, `level`, `cap <s>`, `tone 1200|2200 <ms>`,
   `selftest`, `stats`.

**Aceptación** (ESP32 en la placa, power bank, **modo LAZO**, una resistencia de
250 Ω entre LAZO+ y LAZO− o el modo ALIMENTAR de la Fase 1b sin transmisor)
- `fs` = 38 400 Hz ± 2 %.  `selftest` 100/100 ecos correctos.
- Captura de 1 s: media del ADC ≈ 1.32 V y picos en 1200/2200 Hz durante TX.

---

## Fase 1b — Medición, relevador e interruptores (NUEVA)

**Tareas**
1. `meas_ads1115.{h,cpp}` (Wire, 0x48, GPIO21/22): single-shot a 128 SPS alternando
   AIN0−AIN1 (PGA ±0.256 V) y AIN2−AIN3 (PGA ±2.048 V); convertir con
   `hart::shunt_counts_to_ma()` y `terminal_counts_to_v()` **y el signo invertido del
   voltaje** (AIN2 = LAZO−, AIN3 = LAZO+). Promedio móvil de 4 lecturas.
2. Implementar `hart::LoopPowerIO` (relevador en GPIO19 + medición) y llamar
   `LoopPower::poll()` cada 100 ms en una tarea del core 0. Mostrar
   `loop_event_text()` tal cual.
3. Leer el DIP ESCRITURA (GPIO18, `INPUT_PULLUP`, activo en bajo) con antirrebote.
4. Calibración de mA y V de 2 puntos con un multímetro patrón (`two_point_cal`),
   guardada en NVS. Comandos de CLI: `meas`, `power on|off`, `cal ma <ref1> <ref2>`,
   `cal v <ref1> <ref2>`.
5. Apagado automático del modo ALIMENTAR tras `LOOP_AUTO_OFF_MIN` sin uso.

**Aceptación** (banco)
- Sin nada en bornes: `power on` → evento "no circula corriente"; LED1 encendido;
  `meas` ≈ 22–23 V en bornes.
- Con un transmisor: `meas` coincide con el multímetro en serie (±0.01 mA después de
  calibrar) y el voltaje en bornes con el voltímetro (±2 %).
- Con 24 V externos en bornes (simulando lazo vivo): `power on` se niega
  ("hay voltaje en bornes...") y K1 NO cierra.
- Con un transmisor de 4 hilos conectado como en `conexiones_v2` (JP2 puesto):
  `meas` muestra su corriente y `power on` se niega ("ya circula corriente...").
- Corto entre LAZO+ y LAZO− con `power on`: evento de sobrecorriente en < 1 s; nada
  se calienta de más (Q1 tibio).
- DIP ARMAR 24V en OFF: `power on` → "no apareció voltaje..." y K1 abierto.

---

## Fase 2 — Maestro HART y modo escucha

**Tareas**
1. `hart_master` (portable en `src/hart/` con interfaz de PHY, probado en PC con
   `sim_device.h`): escuchar antes de hablar, timeout 400 ms, 2 reintentos, preámbulos
   10 hasta el cmd 0 y luego `max(5, cmd0.min_preambles_m2s)`; descarta el eco propio;
   maneja burst (transmitir dentro de RT2).
2. CLI: `scan [max]`, `info`, `pv`, `status` (cmd 48), `sniff on|off`, `raw <hex>`
   (SOLO si `is_write_command()` es falso; si no, rechazar y sugerir la Fase 5).
3. Pruebas en PC contra `sim_device.h` (sin respuesta, checksum malo, código 64,
   dirección 5, equipo en burst).

**Aceptación** (banco en modo ALIMENTAR con un transmisor real)
- `scan` lo encuentra; `info` coincide con su placa / con un comunicador comercial.
- `pv` coincide con la medición de mA de la placa (±0.05 mA) y con el % de rango.
- 200 transacciones seguidas sin fallas (o con reintentos exitosos).

---

## Fase 3 — Interfaz web en el teléfono

1. WiFi AP (`HART-DIY-xxxx`), página única embebida (< 80 KB, sin CDNs).
2. Pantalla principal: **selector de modo** (LAZO / ALIMENTAR) con el estado real del
   relevador y la medición (mA y V en bornes), escanear, tarjeta del equipo, PV grande,
   barra 4-20 mA, estado decodificado, variables dinámicas, gráfica de 2 min, escucha.
3. API JSON: `GET /api/scan`, `/api/device?addr=`, `/api/pv?addr=`, `/api/meas`,
   `POST /api/power {on:bool}`, `/api/sniff`, `/api/stats`, `/api/export?addr=`.
4. **Exportar a inventario** (JSON y CSV): `tag, long_tag, descriptor, message, fecha,
   fabricante_id, fabricante, tipo_equipo, id_equipo, hart_rev, rev_equipo, rev_sw,
   rev_hw, lrv, urv, unidades, amortiguamiento_s, funcion_transferencia, alarma,
   proteccion_escritura, numero_serie_sensor, limites_sensor, ma_medido, v_bornes`.

**Aceptación**
- Safari (iPhone) y Chrome (Android): escanear, PV en vivo ≥ 2 veces/s, cambiar de modo
  con el enclavamiento visible, exportar el JSON del equipo.
- Aviso permanente de áreas clasificadas; indicador del DIP ESCRITURA (ON/OFF).

---

## Fase 4 — Calidad y calibración

1. NVS: amplitud TX, centro del DAC, umbrales de portadora, maestro primario/secundario,
   contraseña WiFi, calibraciones de mA/V.
2. Calibración del centro del DAC (escalón mínimo al cerrar el switch).
3. Medidor de nivel de portadora en mVpp; registro en LittleFS descargable.
4. Barrido multidrop 0..63 y manejo robusto de burst.

---

## Fase 5 — Escritura HART con candados (NUEVA; el usuario ya la pidió)

El núcleo ya trae todo lo portable y probado (`hart_write`, `hart_write_guard`,
`hart_trim`). Esta fase es integración + interfaz. **Nada sale al lazo sin pasar por
`WriteSession::prepare()` → confirmación del usuario → `commit()`.**

**Tareas**
1. `GuardContext` real: `compiled_in = HART_ALLOW_WRITES`, `switch_on` = DIP
   ESCRITURA, `identified/device_id/hart_rev/write_protect` de cmd 0 + cmd 15 de la
   sesión actual, `loop_mode` de `LoopPower`, `loop_ack` y `expert` de la interfaz.
2. Flujo web de cada escritura: formulario → `POST /api/write/prepare` (devuelve
   resumen "antes → después", riesgo y token) → pantalla de confirmación (en modo
   LAZO con casilla "el lazo está en manual / bypass autorizado") → `POST
   /api/write/commit {token}` → transacción → `classify_rc` + `echo_matches` →
   **releer** y mostrar antes/después → bitácora en LittleFS.
3. Pantallas: (a) Identificación: TAG, descriptor, fecha, mensaje, TAG largo, número
   de ensamble; (b) Rango: LRV/URV + unidades (cmd 35), "fijar con el proceso"
   (36/37), unidades (44), amortiguamiento (34), función de transferencia (47);
   (c) Cero de la PV (43) con aviso; (d) **Prueba de lazo** (`run_loop_check`
   4/8/12/16/20 mA) y **Ajuste 4-20 mA asistido** (`run_current_trim`) usando la
   medición de la placa en modo ALIMENTAR, o tecleando la lectura del multímetro en
   modo LAZO; (e) Experto: dirección de sondeo (6), reinicio (42), comando específico
   con bytes en hexadecimal.
4. `FixedCurrentWatchdog` activo con cualquier corriente fija: botón grande "SALIR DE
   CORRIENTE FIJA", y salida automática al cerrar la página o perder la conexión.
5. Pruebas en PC nuevas para lo que se agregue (p. ej. el armado de la bitácora).

**Aceptación** (banco en modo ALIMENTAR, con un transmisor de pruebas)
- Con el DIP ESCRITURA en OFF ninguna escritura sale (la trama no aparece en `sniff`).
- Escribir TAG/descriptor y releerlos; cambiar rango y amortiguamiento y releer;
  un equipo protegido contra escritura se bloquea antes de transmitir.
- Prueba de lazo 4/12/20 mA: la medición de la placa coincide con el multímetro.
- Ajuste 4-20 mA: después, 4.000 y 20.000 mA ± 0.002 mA en el multímetro patrón, y el
  transmisor fuera de corriente fija al terminar (también si se interrumpe a la mitad).

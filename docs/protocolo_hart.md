# Referencia rápida del protocolo HART (lo que usa este proyecto)

La especificación oficial es de la FieldComm Group (HCF_SPEC-54 capa física,
HCF_SPEC-081 enlace, HCF_SPEC-127 comandos universales, HCF_SPEC-183 tablas
comunes). Esta hoja resume lo necesario para leer equipos. Ante cualquier duda,
manda la hoja de datos HART del fabricante del transmisor ("HART Field Device
Specification").

## 1. Capa física (Bell 202 FSK)

| Parámetro | Valor |
|---|---|
| Velocidad | 1200 bit/s (±1 %) |
| '1' (marca) / '0' (espacio) | 1200 Hz / 2200 Hz, fase continua |
| Carácter | 1 start + 8 datos (LSB primero) + paridad **impar** + 1 stop = 11 bits = 9.167 ms |
| Señal del equipo de campo | ≈ 1 mA pp → 250 mVpp sobre 250 Ω |
| Señal del maestro | ≈ 500 mVpp (voltaje) |
| Detección de portadora | debe detectar ≥ 120 mVpp y no detectar ≤ 80 mVpp |
| Resistencia de lazo | 230–1100 Ω (típico 250 Ω) |

## 2. Trama

```
[preámbulo 0xFF × 5..20][delim][dirección 1|5][exp 0..3][cmd][byte count][datos…][checksum]
```

- **Checksum**: XOR de todos los bytes desde el delimitador hasta el último dato.
- **Byte count**: número de bytes de datos. En respuestas incluye los 2 bytes de estado.
- Entre caracteres no puede haber un hueco mayor a 1 carácter.

### Delimitador

| bit | significado |
|---|---|
| 7 | 0 = dirección corta (1 byte), 1 = larga (5 bytes) |
| 6-5 | número de bytes de expansión (normalmente 0) |
| 4-3 | capa física (0 = asíncrona FSK) |
| 2-0 | 1 = BACK (burst), 2 = STX (maestro→equipo), 6 = ACK (respuesta) |

Valores comunes: `02` / `82` petición, `06` / `86` respuesta, `01` / `81` burst.

### Dirección

- **Corta** (solo con cmd 0 o equipos HART 5 viejos): bit 7 = maestro primario
  (1) o secundario (0); bit 6 = equipo en burst; bits 5-0 = dirección de sondeo
  (0–15 en HART 5, 0–63 en HART 6/7).
- **Larga** (5 bytes): byte 0 = bit7 maestro, bit6 burst, bits 5-0 = 6 bits bajos del
  byte 1 de la respuesta del cmd 0; byte 1 = byte 2 de la respuesta del cmd 0;
  bytes 2-4 = ID del equipo (bytes 9-11 del cmd 0). En HART 7 los bytes 1-2 del
  cmd 0 son el "tipo de equipo expandido"; en HART 5 son fabricante y tipo. La regla
  de armado es la misma.

## 3. Estado en las respuestas (2 bytes antes de los datos)

**Primer byte**
- bit 7 = 1 → **error de comunicación** (el equipo recibió mal nuestra trama):
  0x40 paridad vertical, 0x20 overrun, 0x10 framing, 0x08 checksum, 0x02 buffer lleno.
- bit 7 = 0 → **código de respuesta** del comando: 0 OK, 2 selección inválida,
  3/4 parámetro muy grande/pequeño, 5 muy pocos datos, 6 error específico del equipo,
  7 protegido contra escritura, 16 acceso restringido, 32 ocupado,
  64 comando no implementado (otros: ver el manual del comando).

**Segundo byte (estado del equipo)**: 0x80 falla del equipo, 0x40 configuración
cambiada, 0x20 arranque en frío, 0x10 más estado disponible (cmd 48), 0x08 corriente
de lazo fija, 0x04 corriente saturada, 0x02 variable no primaria fuera de límites,
0x01 PV fuera de límites.

## 4. Comandos de lectura

| Cmd | Nombre | Datos de respuesta (sin los 2 de estado) |
|---|---|---|
| 0 | Leer identificador único | 0: 254; 1-2: fabricante+tipo (H5) o tipo expandido (H7); 3: preámbulos mín. maestro→equipo; 4: revisión HART (5/6/7); 5: rev. del equipo; 6: rev. software; 7: rev. hardware (bits 7-3) + señalización (2-0); 8: banderas; 9-11: ID del equipo. H6+: 12 preámbulos equipo→maestro; 13 máx. variables; 14-15 contador de cambios de configuración; 16 estado extendido. H7: 17-18 fabricante (16 bits); 19-20 marca privada; 21 perfil |
| 1 | Leer PV | 0: unidades; 1-4: PV (float) |
| 2 | Corriente y % de rango | 0-3: mA (float); 4-7: % (float) |
| 3 | Variables dinámicas + corriente | 0-3: mA; luego por cada variable (PV, SV, TV, QV): 1 byte de unidades + float |
| 12 | Leer mensaje | 0-23: 32 caracteres en ASCII empaquetado |
| 13 | TAG, descriptor, fecha | 0-5: TAG (8 car.); 6-17: descriptor (16 car.); 18 día, 19 mes, 20 año−1900 |
| 14 | Info del sensor de la PV | 0-2: n.º de serie; 3: unidades; 4-7: límite sup.; 8-11: límite inf.; 12-15: span mínimo |
| 15 | Info del equipo | 0: alarma; 1: función de transferencia; 2: unidades de rango; 3-6: URV; 7-10: LRV; 11-14: amortiguamiento (s); 15: protección de escritura; 16: (250); 17 (H6+): banderas del canal analógico |
| 20 | TAG largo (H6+) | 0-31: ISO Latin-1 |
| 48 | Estado adicional | bytes específicos del equipo (mostrar en hex) |

**Lista blanca de lecturas** (`hart::is_read_command()`): 0–3, 7–9, 11–16, 20, 21, 33, 48,
50, 54, 57, 60, 62, 63, 70, 74, 76, 80, 81, 84, 86, 94, 95, 105 y 115. Es lo único que el
maestro manda sin candados (incluido `raw`). **Todo lo demás es escritura**
(`is_write_command()` = no está en la lista) y pasa por los candados de la sección 4b.

**Flotantes**: IEEE-754 de 32 bits, byte más significativo primero.
`7F A0 00 00` (NaN) = "valor no disponible".

**ASCII empaquetado**: 6 bits por carácter, 4 caracteres en 3 bytes, solo mayúsculas.
Decodificar: `c = v & 0x3F; if (c < 0x20) c |= 0x40;`.

## 4b. Comandos de escritura (implementados en `src/hart/hart_write.*`)

Todos pasan por los candados de `hart_write_guard.h`. Riesgo: **I** = informativo
(no mueve los 4-20 mA), **C** = cambia lo que ve el DCS, **S** = fuerza la salida o
reinicia el equipo.

| Cmd | Nombre | Datos de la petición | Riesgo | Notas |
|---|---|---|---|---|
| 6 | Escribir dirección de sondeo | H5: 0 dirección (0–15). H6/7: 0 dirección (0–63), 1 modo de corriente (0 = fija 4 mA, 1 = activa) | S, experto | en HART 5, dirección ≠ 0 deja el lazo en 4 mA fijos |
| 17 | Escribir mensaje | 0-23 ASCII empaquetado (32 car.) | I | |
| 18 | Escribir TAG, descriptor, fecha | 0-5 TAG (8), 6-17 descriptor (16), 18 día, 19 mes, 20 año−1900 | I | acentos se convierten (á→A, ñ→N) |
| 19 | Escribir número de ensamble final | 0-2 entero de 24 bits | I | |
| 22 | Escribir TAG largo (H6+) | 0-31 ISO Latin-1, relleno con 0x00 | I | |
| 34 | Escribir amortiguamiento de la PV | 0-3 float (s) | C | código 8 = se ajustó al más cercano (el eco trae el real) |
| 35 | Escribir rango de la PV | 0 unidades, 1-4 URV, 5-8 LRV (float) | C | 9/10 LRV alto/bajo, 11/12 URV alto/bajo, 13 fuera de límites, 14 aviso span chico |
| 36 / 37 | URV / LRV = proceso actual | — | C | aplicar la presión/temperatura real antes |
| 38 | Borrar bandera de config. cambiada | H7: 0-1 contador de cambios | C | solo maestro primario (bloqueado por defecto) |
| 40 | Entrar/salir de corriente fija | 0-3 float mA (0 = salir) | S | 11 = equipo en multidrop |
| 41 | Autoprueba | — | S | puede responder 32 (ocupado) |
| 42 | Reinicio del equipo | — | S, experto | puede no responder |
| 43 | Cero de la PV | — | C | 9/10 proceso aplicado alto/bajo |
| 44 | Escribir unidades de la PV | 0 código de unidades | C | |
| 45 | Ajuste de cero del lazo | 0-3 float mA medidos a 4 mA | S | requiere cmd 40 activo (si no, código 9) |
| 46 | Ajuste de ganancia del lazo | 0-3 float mA medidos a 20 mA | S | requiere cmd 40 activo |
| 47 | Escribir función de transferencia | 0 código (0 lineal, 1 raíz cuadrada) | C | |
| 49 | Escribir n.º de serie del sensor | 0-2 entero de 24 bits | I | |
| 59 | Escribir preámbulos de respuesta | 0 número (5–20) | I | |
| 128–253 | Específicos del fabricante | según el manual | S, experto | se tratan como escritura aunque lean |
| cualquier otro | No es lectura conocida (p. ej. 31 extendido, 39 grabar EEPROM, 71 bloquear, 109 burst, 254/255) | — | S, experto | `is_write_command()` = no está en la lista blanca `is_read_command()` |

**Ajuste 4-20 mA (HCF_SPEC-151, "Loop Current Trim")**: cmd 40 a 4 mA → medir con un
patrón → cmd 45 con lo medido → cmd 40 a 20 mA → medir → cmd 46 → verificar 4 mA →
cmd 40 con 0. Lo hace `run_current_trim()`; siempre sale de corriente fija.

**Códigos de respuesta en escrituras**: 0 = OK; 8 = aviso (ajustado al valor posible
más cercano); 14 (cmd 35/36/37) = aviso de span chico; 7 = protegido contra escritura;
16 = acceso restringido (bloqueo local o de otro maestro); 32/33/34 = ocupado o
respuesta demorada (reintentar); 64 = no implementado. En error el equipo NO manda datos.

## 5. Tiempos del enlace

| Timer | Caracteres | ms |
|---|---|---|
| STO (el equipo debe responder dentro de) | 28 | 256.7 |
| RT1 maestro primario | 33 | 302.5 |
| RT1 maestro secundario | 41 | 375.8 |
| RT2 (concesión de enlace) | 8 | 73.3 |
| HOLD | 2 | 18.3 |
| Hueco máximo entre caracteres | 1 | 9.2 |

## 6. Tablas comunes (subconjunto incluido en el firmware)

**Unidades**: 1 inH2O@68°F, 2 inHg, 3 ftH2O, 4 mmH2O@68°F, 5 mmHg, 6 psi, 7 bar, 8 mbar,
9 g/cm², 10 kg/cm², 11 Pa, 12 kPa, 13 torr, 14 atm, 19 m³/h, 24 L/s, 32 °C, 33 °F,
35 K, 36 mV, 37 Ω, 39 mA, 41 L, 43 m³, 44 ft, 45 m, 47 in, 48 cm, 49 mm, 51 s, 57 %,
58 V, 59 pH, 61 kg, 62 t, 75 kg/h, 78 t/h, 92 kg/m³, 145 inH2O@60°F, 237 MPa,
238 inH2O@4°C, 239 mmH2O@4°C, 250 no usado, 251 ninguna, 252 desconocida, 253 especial.

**Fabricantes (ID de 8 bits)**: 0x11 Endress+Hauser, 0x13 Fisher Controls, 0x14 Foxboro,
0x15 Fuji, 0x17 Honeywell, 0x1A/0x12/0x16/0x05 ABB, 0x26 Rosemount (Emerson),
0x2A Siemens, 0x2F Metso, 0x30 Flowserve, 0x36 Yamatake/Azbil, 0x37 Yokogawa,
0x56 Magnetrol, 0x57 Metso/Valmet, 0x61 Knick, 0x62 VEGA. La lista oficial completa
está en la base de datos de la FieldComm Group; muestra siempre también el código
numérico.

## 7. Fuentes públicas útiles

- FieldComm Group, artículo "How is Character Time calculated?" (timers del enlace).
- Notas de aplicación de TI (AFE881H1/DAC8742H) y onsemi (A5191HRT, NCN5192):
  niveles de la capa física y detección de portadora.
- Paquete de Python `hart-protocol` (PyPI) y `PyHART`: estructuras de comandos para
  comparar resultados.

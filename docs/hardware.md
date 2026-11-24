# Hardware v2 "todo en uno": diseño, fabricación, puesta en marcha y calibración

Planos completos en `hardware/planos_hart_diy_v2.pdf` (esquemático de 2 hojas, PCB 1:1,
montaje, conexiones por modo, BOM). Este documento explica el porqué de cada bloque y
cómo probarlo.

## 1. Bloques

```
 power bank ─USB─► ESP32 (VIN = 5 V) ──► 3V3 ──► front-end HART y ADS1115
                        │
                        └─ 5 V ─JP1─► MT3608 (24.0 V) ─D7─┐
 FUENTE EXT (J3, 20–30 V) ──────────────────────── D8 ───┴─► VSUP ─► filtro + limitador
                                                                        (Q1, Q2, ~31 mA)
                                                                              │ VOUT
            LAZO+ (J1-1) ◄── R22 240 Ω ◄── K1 polo 1 ◄────────────────────────┘
            LAZO− (J1-2) ──► K1 polo 2 ──► shunt R23 10 Ω ──► W1 ──► GND
   front-end: LAZO+ ─R1─C1─► LOOP_A ◄─C2─R2─ LAZO−   (aislado en DC, como en la v1)
```

- **Front-end HART (hoja 1)**: igual que la v1. C1/C2 (2.2 µF ≥100 V) aíslan en DC;
  receptor pasa-banda 480 Hz–4 kHz con U1A (ganancia ≈ 2.7) centrado en VREF = 1.32 V;
  transmisor: DAC (GPIO25) → Sallen-Key 5 kHz (U1B) → switch U2 (TX_EN = **GPIO33**)
  → C8 → R10 → LOOP_A. En reposo el TX no carga el lazo.
- **24 V desde el power bank (hoja 2, E–F)**: el MT3608 eleva los 5 V del USB a 24 V.
  D7/D8 hacen un OR con la FUENTE EXT (gana la mayor; D8 también protege contra
  polaridad invertida). R15·C17 + Q1 forman un multiplicador de capacitancia que limpia
  el rizo del elevador (−56 dB a 1.2 kHz); Q2 + R17 limitan la corriente a ~31 mA.
  D5 impide que un voltaje externo regrese hacia Q1.
- **Relevador de modo K1 (hoja 2, G)**: en reposo los bornes quedan solo con el
  acoplamiento HART y los divisores de 4.7 MΩ (modo LAZO). Energizado conecta los 24 V
  a LAZO+ **a través de R22 (240 Ω)** y regresa LAZO− por el shunt (modo ALIMENTAR).
  Q3 maneja la bobina desde GPIO19; el DIP **ARMAR 24V** corta la base de Q3 por
  hardware; LED1 rojo = "24 V en bornes".
- **Por qué R22 va del lado LAZO+**: el front-end mide LAZO+ contra su tierra. Con la
  carga del lado positivo, cuando la placa alimenta, la señal HART aparece completa en
  LAZO+ y LAZO− queda a 10 Ω de tierra. Simulado con el circuito completo
  (`hardware/sim/sim_hart_ac.py`):

  | Modo | Carga que ve el transmisor | RX en el ADC por 1 mApp | TX en bornes por 1 Vpp |
  |---|---|---|---|
  | LAZO (lazo con 250 Ω) | 247 Ω | 655 mVpp | 348 mVpp |
  | ALIMENTAR | 290 Ω | 750 mVpp | 443 mVpp |
  | 4 HILOS | 247 Ω | 659 mVpp | 411 mVpp |

- **Medición (hoja 2, H)**: ADS1115 de 16 bits por I2C (GPIO21/22). AIN0−AIN1 = shunt
  de 10 Ω (mA, PGA ±0.256 V); AIN2/AIN3 = divisores 4.7 MΩ/100 kΩ de LAZO−/LAZO+
  (V en bornes = −(AIN2−AIN3) × 48). W1 une el shunt a tierra en un solo punto.
- **Interruptor DIP SW1**: 1 = **ESCRITURA HART** (GPIO18 a GND = permitido),
  2 = **ARMAR 24V** (permite que K1 cierre).

Etapa de 24 V simulada con ngspice (`hardware/sim/resultados.txt`):

| Magnitud | Valor |
|---|---|
| Voltaje en bornes del transmisor a 4 / 12 / 20 mA | 21.3 / 18.6 / 15.9 V (14.0 V a 20 mA con TIP31C de β bajo) |
| Límite de corriente en corto | 30.7–31.7 mA |
| Disipación de Q1 en corto (sin disipador) | 0.4–0.9 W (el firmware corta a los 0.5 s) |
| Rizo del elevador en bornes a 1.2 / 2.2 kHz | −56 / −60 dB |
| Consumo del power bank alimentando un transmisor a 20 mA | ≈ 0.6 W + ESP32 con WiFi (≈ 0.5–0.8 W): ~250 mA a 5 V |

## 2. Modos de conexión (dibujos en `hardware/conexiones_v2.pdf`)

| Modo | Cuándo | Cables | K1 | SW1-2 ARMAR | JP1 | JP2 |
|---|---|---|---|---|---|---|
| **LAZO** | lazo vivo del DCS/PLC (ya tiene fuente y resistencia) | LAZO+/LAZO− en paralelo con el transmisor o con la resistencia del DCS | reposo | **OFF** | indistinto | quitado |
| **ALIMENTAR** (power bank) | banco: transmisor de 2 hilos solo | transmisor + a LAZO+, − a LAZO− | cerrado (`power on`) | ON | puesto | quitado |
| **FUENTE EXT** | banco con tu fuente de 24 V (20–30 V) | fuente + a J3 +, − a J3 COM; transmisor a LAZO+/LAZO− | cerrado (`power on`) | ON | quitado (o puesto: gana la mayor) | quitado |
| **4 HILOS** | transmisor con salida activa (fuente propia) | mA+ a LAZO+, mA− a J3 COM | reposo | OFF | indistinto | **puesto** |

Ninguno necesita resistencia externa. En modo LAZO la resistencia ya está en el lazo
del DCS; en los demás la pone la placa (R22 + R23 = 250 Ω).

## 3. Por qué estas piezas

- **MT3608** (módulo de ~1 USD): eleva 5 → 24 V con > 100 mA de margen. El filtro y
  el limitador están en la placa, así que el módulo no necesita ser de buena calidad.
- **TIP31C parado y sin disipador**: en operación normal disipa < 0.1 W. En corto,
  0.4–0.9 W hasta que el firmware abre K1 (0.5 s); aun sostenido lo aguanta al aire.
- **Relevador** en lugar de un MOSFET: en modo LAZO desconecta físicamente la etapa de
  24 V del lazo vivo (sin fugas ni diodos parásitos hacia el DCS).
- **ADS1115** en lugar del ADC del ESP32: 16 bits y entrada diferencial para medir mA
  con 0.01 mA de resolución útil (prueba de lazo y ajuste 4-20 mA).
- **CD4066** no (a 3.3 V su resistencia y umbral no sirven); usa **74HC4066**.
- **LM358 / TL072** no (no son rail-to-rail a 3.3 V); usa MCP6002, MCP6022, TLV2372
  u OPA2340 (mismo pinout DIP-8).
- **Chip módem HART** (AD5700-1, DS8500): QFN difícil de soldar a mano; el ESP32 hace
  el módem por software. Sería el camino si algún día necesitas cumplimiento formal.

## 4. Fabricación de la PCB (planchado de tóner)

1. Tarjeta de **147.3 × 116.8 mm**: compra baquelita de **15 × 15 cm** (o 15 × 20 cm).
2. Imprime la página de cobre del PDF **a tamaño real (100 %, sin "ajustar a página")**
   con impresora **láser**, o saca una **fotocopia láser** en papel couché/fotográfico.
   Una impresora de inyección de tinta (como la Epson L3150) no sirve para planchar:
   imprime el PDF en papel normal y llévalo a una copiadora láser.
3. Verifica con regla la barra de escala de 50 mm y el tamaño de la tarjeta.
4. **No espejes** la impresión: el texto "HART DIY v2.0" se ve al revés en el papel y
   queda al derecho en el cobre.
5. Lija fino, limpia con alcohol, plancha 3–5 min con presión pareja, remoja y retira
   el papel. Retoca huecos con plumón permanente. Graba en cloruro férrico tibio con
   agitación y limpia el tóner con acetona.
6. Barrenos: **0.8 mm** resistencias, diodos chicos, capacitores, CI, transistores TO-92,
   DIP switch y LED; **0.9 mm** C1/C2, K1 y R22; **1.0 mm** tiras del ESP32 y del
   ADS1115, JP1/JP2, D7/D8 y puntos de prueba; **1.1 mm** MT3608 y Q1; **1.3 mm**
   borneras; **3.2 mm** esquinas.
7. Revisa con lupa y multímetro que no haya puentes entre pistas. El plano de tierra
   cubre casi toda la tarjeta: revisa sobre todo los pads que NO son de GND.

## 5. Montaje (en este orden)

1. **Puentes de alambre** (líneas rojas en la vista de montaje, del lado de componentes)
   y **W1**. Van primero porque quedan debajo de otras piezas.
2. Resistencias y diodos (cuida la banda de los diodos), **R22 de ½ W**.
3. Bases DIP-8 y DIP-14 (no sueldes los CI directo), DIP switch SW1.
4. Capacitores cerámicos, transistores (Q2 BC547 y Q3 2N2222A tienen **pinouts
   distintos**: sigue el dibujo de cada uno), Q1 TIP31C parado.
5. **K1**: antes de soldarlo, con el multímetro: en reposo 4–8 y 13–9 **abiertos**; con
   5 V entre 1 y 16 debe sonar el clic y cerrar ambos.
6. Electrolíticos (polaridad), capacitores de película (C1/C2: usa los barrenos de 10 o
   15 mm según tu pieza), LED1, tiras JP1/JP2 y borneras.
7. **Tiras hembra del ESP32**: la izquierda en su fila; la derecha en la fila (0.9" o
   1.0") que coincida con tu DevKit. Mide tu DevKit antes de soldar.
8. **ADS1115**: tira hembra de 10 pines (el módulo se enchufa con sus pines hacia abajo).
9. **MT3608: ajústalo a 24.0 V ANTES de soldarlo.** Aliméntalo con 5 V (cable USB
   cortado o fuente), mide OUT+ y gira el potenciómetro multivuelta hasta 24.0 V (al
   principio puede no cambiar: sigue girando). Luego une sus 4 pads a la placa con
   tramos de alambre rígido (IN+, IN−, OUT+, OUT−).
10. Puntos de prueba TP1–TP7: argollas de alambre.

## 6. Puesta en marcha (en este orden; no te saltes pasos)

Sin ESP32, sin U1/U2/U4, **JP1 quitado, SW1 ambos en OFF**:
1. Continuidad: 5V–GND, 3V3–GND y VSUP(TP6)–GND **sin corto**; LAZO+ y LAZO− a GND
   **abiertos**; LAZO+ a LAZO− abierto.

Con el ESP32 (firmware de la Fase 0 o 1, que deja GPIO19 en bajo), power bank:
2. TP7 (5V) ≈ 4.8–5.1 V; 3V3 ≈ 3.3 V; **TP3 (VREF) = 1.32 V ± 0.03 V**; LED1 apagado.
3. Pon **JP1**: **TP6 ≈ 23.7 V** (24 V menos D7). Bornes LAZO: 0 V (K1 en reposo).
4. Coloca U1, U2 y el ADS1115. TP1 (ADC) ≈ 1.32 V; TP5 (LOOP_A) ≈ 0 V; TP2 (T) ≈ 1.3 V.
5. Fase 1 de `docs/PLAN.md`: resistencia de 250 Ω entre LAZO+ y LAZO−, `fs`, `level`,
   `tone 1200 2000` (≈ 0.4 Vpp en los bornes), `selftest` 100/100.
6. Fase 1b: `meas` con los bornes al aire ≈ 0 mA y 0 V. **SW1-2 ARMAR en ON** y
   `power on` sin nada conectado: LED1 encendido, ≈ 23 V en bornes y aviso "no circula
   corriente". `power off`.
7. Con un transmisor conectado: `power on` → la corriente de `meas` debe coincidir con
   un multímetro en serie. Luego `scan` / `info` (Fase 2).

## 7. Calibración

- **mA (2 puntos)**: multímetro patrón en serie con el transmisor en modo ALIMENTAR;
  con corriente fija de 4 y 20 mA (o cualquier par de valores) usa `cal ma <ref1>
  <ref2>`. Queda en NVS. Repite si cambias R23.
- **V en bornes (2 puntos)**: voltímetro en LAZO+/LAZO−, `cal v <ref1> <ref2>`.
- **Umbrales de portadora**: con `level` mide el piso de ruido y la respuesta del
  equipo. Con 250 Ω y un equipo típico se ven ≈ 400 cuentas pico. Los de fábrica
  (ON 165 / OFF 140) equivalen a ≈ 100 y 85 mVpp en el lazo.
- **Centro del DAC** (`HART_DAC_CENTER`): que TP2 y TP3 difieran < 20 mV en reposo.
- **Amplitud de TX** (`HART_DAC_AMPLITUDE`): 46 ≈ 0.4–0.5 Vpp en el lazo. Si un equipo
  no responde y la captura muestra que sí transmitimos, súbela a 55–60.

## 8. Problemas comunes

| Síntoma | Causa probable |
|---|---|
| TP3 ≠ 1.32 V | R12/R13 intercambiadas o mal valor |
| TP6 muy diferente de 23.7 V | MT3608 sin ajustar, JP1 quitado, D7 al revés |
| `power on` → "no apareció voltaje" | SW1-2 ARMAR en OFF, JP1 quitado, Q3 mal orientado, D6 en corto, K1 mal soldado |
| `power on` → "hay voltaje en bornes" | estás en un lazo vivo (correcto que se niegue) o hay una fuente en LAZO |
| `power on` → "ya circula corriente con el relé abierto" | JP2 puesto con un transmisor de 4 hilos (correcto que se niegue) |
| Sobrecorriente al alimentar | corto en el cableado, transmisor al revés con diodo de protección, JP2 puesto |
| Poco voltaje en bornes a 20 mA | TIP31C de β muy bajo o fuente externa baja: usa 24 V (mínimo ~20 V) en FUENTE EXT |
| Sin portadora nunca | modo LAZO sin resistencia en el lazo, J1 flojo, ganancia baja (R4/R5) |
| Portadora siempre activa | ruido: cables largos, WiFi cerca de GPIO34, rizo del elevador (prueba con FUENTE EXT y JP1 quitado) |
| El equipo no entiende nuestras tramas | amplitud TX baja, U2 sin VCC, TX_EN no llega (GPIO33), C8 al revés |
| Brinco en la señal 4-20 mA al transmitir | escalón al cerrar el switch: calibra el centro del DAC |
| mA medido con error fijo | falta calibrar; W1 sin soldar; R23 no es de 1 % |
| Todo se apaga solo a los pocos segundos | power bank con apagado automático por bajo consumo: prueba otro (con el WiFi activo casi nunca pasa) |

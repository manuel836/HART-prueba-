# Lista de materiales — Comunicador HART DIY v2 (todo en uno)

| Cant. | Referencias | Valor | Descripción | Aprox. MXN c/u |
|---|---|---|---|---|
| 1 | J1 | LAZO | Bornera de tornillo 2 polos paso 5.08 mm (LAZO+ / LAZO-) | 8 |
| 1 | J3 | FUENTE | Bornera de tornillo 2 polos paso 5.08 mm (FUENTE EXT + / COM) | 8 |
| 2 | R1, R2 | 100 | Resistencia 100 Ω 1/4 W 1 % película metálica | 1 |
| 2 | C1, C2 | 2.2uF 100V | Capacitor de poliéster 2.2 µF ≥100 V (paso 10 o 15 mm) | 15 |
| 1 | R3 | 47k | Resistencia 47 kΩ 1/4 W | 1 |
| 4 | D1, D2, D3, D4 | 1N4148 | Diodo 1N4148 | 1 |
| 1 | C3 | 10nF | Capacitor 10 nF cerámico/poliéster 50 V | 2 |
| 1 | R4 | 33k | Resistencia 33 kΩ 1/4 W 1 % | 1 |
| 3 | R5, R27, R29 | 100k | Resistencia 100 kΩ 1/4 W 1 % | 1 |
| 1 | C4 | 390pF | Capacitor 390 pF cerámico C0G/NP0 | 2 |
| 6 | R6, R16, R18, R20, R24, R25 | 1k | Resistencia 1 kΩ 1/4 W | 1 |
| 1 | C5 | 10nF | Capacitor 10 nF cerámico 50 V | 2 |
| 1 | U1 | MCP6002 | Op-amp dual rail-to-rail MCP6002-I/P (DIP-8) + base DIP-8. Alt.: MCP6022, TLV2372, OPA2340 | 30 |
| 3 | R7, R8, R13 | 10k | Resistencia 10 kΩ 1/4 W 1 % | 1 |
| 1 | C6 | 4.7nF | Capacitor 4.7 nF cerámico C0G o poliéster | 2 |
| 1 | C7 | 2.2nF | Capacitor 2.2 nF cerámico C0G o poliéster | 2 |
| 1 | U2 | 74HC4066 | Switch analógico cuádruple 74HC4066N (DIP-14) + base DIP-14. NO usar CD4066 | 15 |
| 1 | R9 | 100k | Resistencia 100 kΩ 1/4 W | 1 |
| 1 | C8 | 10uF | Electrolítico 10 µF 16 V (+ hacia U2) | 3 |
| 1 | R10 | 100 | Resistencia 100 Ω 1/4 W | 1 |
| 1 | R11 | 100k | Resistencia 100 kΩ 1/4 W, parada (pull-down de TX_EN) | 1 |
| 1 | R14 | 10 | Resistencia 10 Ω 1/4 W | 1 |
| 1 | C11 | 47uF | Electrolítico 47 µF 16 V | 4 |
| 1 | C12 | 100nF | Capacitor 100 nF cerámico (desacoplo U1) | 2 |
| 1 | C13 | 100nF | Capacitor 100 nF cerámico (desacoplo U2) | 2 |
| 1 | R12 | 15k | Resistencia 15 kΩ 1/4 W 1 % | 1 |
| 1 | C9 | 10uF | Electrolítico 10 µF 16 V | 3 |
| 4 | C10, C18, C19, C20 | 100nF | Capacitor 100 nF cerámico | 2 |
| 1 | U3 | ESP32 DevKit V1 | ESP32 DevKit V1 DOIT 30 pines + 2 tiras de pines hembra 1×15 (la derecha va en la fila que coincida: 0.9" o 1.0") | (ver abajo) |
| 1 | C14 | 100uF | Electrolítico 100 µF 16 V (entrada del elevador) | 4 |
| 1 | JP1 | BOOST | Tira 1×2 macho + puente (jumper). Quitarlo apaga el elevador | 2 |
| 1 | M1 | MT3608 | Módulo elevador MT3608 (2-24 V -> hasta 28 V). Ajustar a 24.0 V ANTES de conectar; unir con alambre a los 4 pads | 35 |
| 1 | D7 | 1N5819 | Diodo Schottky 1N5819 (OR del elevador) | 2 |
| 1 | D8 | 1N4007 | Diodo 1N4007 (OR y protección de polaridad de FUENTE EXT) | 2 |
| 1 | C16 | 47uF 50V | Electrolítico 47 µF 50 V (6.3 mm, paso 2.5 mm) | 4 |
| 1 | R15 | 2.2k | Resistencia 2.2 kΩ 1/4 W | 1 |
| 1 | C17 | 47uF 50V | Electrolítico 47 µF 50 V (filtro del multiplicador de capacitancia) | 4 |
| 1 | Q1 | TIP31C | Transistor NPN TIP31C (TO-220, parado, sin disipador) | 10 |
| 1 | R17 | 22 | Resistencia 22 Ω 1/4 W (fija el límite en ~30 mA) | 1 |
| 1 | Q2 | BC547 | Transistor NPN BC547 (TO-92: C-B-E con la cara plana al frente) | 3 |
| 1 | D5 | 1N4148 | Diodo 1N4148 (bloquea voltaje externo hacia Q1) | 1 |
| 1 | K1 | HK19F 5V | Relevador DPDT 5 V HK19F-DC5V-SHG (huella DIP-16: bobina 1-16, COM 4/13, NA 8/9) | 25 |
| 1 | D6 | 1N4148 | Diodo 1N4148 (volante de la bobina) | 1 |
| 1 | Q3 | 2N2222A | Transistor NPN 2N2222A (TO-92: E-B-C con la cara plana al frente) | 3 |
| 1 | R19 | 10k | Resistencia 10 kΩ 1/4 W | 1 |
| 1 | SW1 | DIP 2 | Interruptor DIP de 2 posiciones: 1 = ESCRITURA, 2 = ARMAR 24V | 10 |
| 1 | R21 | 10k | Resistencia 10 kΩ 1/4 W (pull-up de ESCRITURA) | 1 |
| 1 | LED1 | Rojo | LED rojo 3 mm: "24 V EN BORNES" | 2 |
| 1 | R22 | 240 1/2W | Resistencia 240 Ω 1/2 W 1 % (carga HART del lado LAZO+; con el shunt suman 250 Ω) | 3 |
| 1 | R23 | 10 1% | Resistencia 10 Ω 1/4 W 1 % metal (shunt de medición de mA) | 1 |
| 1 | W1 | puente | Puente de alambre (une el shunt a tierra en UN solo punto) | (ver abajo) |
| 1 | JP2 | 4 HILOS | Tira 1×2 macho + puente: SOLO para transmisor de 4 hilos con salida activa (mA+ a LAZO+, mA- a COM) | 2 |
| 1 | R26 | 4.7M | Resistencia 4.7 MΩ 1/4 W (LAZO+ -> AIN3) | 1 |
| 1 | R28 | 4.7M | Resistencia 4.7 MΩ 1/4 W (LAZO- -> AIN2) | 1 |
| 1 | U4 | ADS1115 | Módulo ADC ADS1115 16 bits I2C (VDD GND SCL SDA ADDR ALRT A0 A1 A2 A3), con tira de pines | 120 |

| Cant. | Otros materiales | Aprox. MXN c/u |
|---|---|---|
| 1 | ESP32 DevKit V1 DOIT de 30 pines (WROOM-32, DAC en GPIO25). Mide la separación de sus filas: 0.9" o 1.0" | 150 |
| 2 | Tira de pines hembra 1×15 (para el ESP32) + 1 tira hembra 1×10 (ADS1115) | 8 |
| 1 | Tira de pines macho 1×40 (JP1, JP2) + 2 puentes (jumpers) de 2.54 mm | 10 |
| 1 | Base DIP-8 + base DIP-14 (torneadas de preferencia) | 8 |
| 1 | Baquelita (placa fenólica) de una cara 15 × 15 cm (o 15 × 20 cm) | 50 |
| 1 | Cloruro férrico (o persulfato) ~250 ml | 45 |
| 1 | Alambre rígido calibre 22–24 para los puentes A1…An, W1 y las patas del MT3608 (1 m) | 10 |
| 2 | Caimanes o puntas tipo gancho (rojo/negro) para los bornes | 15 |
| 1 | Power bank USB 5 V / 1 A o más, y cable USB para el ESP32 (probablemente ya los tienes) | 0 |

**Total aproximado: ~707 MXN** (precios de menudeo aproximados y variables; los módulos ESP32, ADS1115 y MT3608 son lo más caro). Para comparar: un módem HART USB genérico cuesta ~US$170–320 y uno de marca ~US$450 o más, sin fuente de lazo ni resistencia integradas.

Sustituciones válidas: U1 = MCP6022 / TLV2372 / OPA2340 (DIP-8, rail-to-rail, 3.3 V). U2 = 74HC4066 de cualquier marca (NO CD4066). K1 = cualquier relevador DPDT de 5 V con pinout tipo G5V-2 / HK19F (bobina 1-16, comunes 4/13, NA 8/9). Q1 = TIP31A/B o TIP41C (NO un Darlington como TIP120/122: cambia la caída y el límite). Q3 = PN2222A o BC547 (¡revisa el pinout!). C1/C2 pueden ser electrolíticos NO polarizados de 10 µF 50 V. R23 debe ser de 1 % (de ella depende la medición de mA).

"""
netlist.py — Fuente única de verdad del circuito v2 "todo en uno" (PCB, BOM y verificaciones).
Cada parte: ref, valor, huella, {pin: red}, descripción para la BOM.

Redes principales:
  LP / LN   bornes LAZO+ / LAZO-          VSUP  24 V después del OR de diodos
  VB        salida del elevador MT3608    VEXT  entrada FUENTE EXT (+)
  VOUT      salida limitada (~27-31 mA)   LPS   salida de K1 hacia la resistencia HART
  SHT / SHG extremos del shunt de 10 Ω    5V / 3V3 / GND
"""
PARTS = [
    # ---------------------------------------------------------- bornes
    ('J1', 'LAZO', 'TERM2', {'1': 'LP', '2': 'LN'}, 'Bornera de tornillo 2 polos paso 5.08 mm (LAZO+ / LAZO-)'),
    ('J3', 'FUENTE', 'TERM2', {'1': 'VEXT', '2': 'GND'}, 'Bornera de tornillo 2 polos paso 5.08 mm (FUENTE EXT + / COM)'),
    # ---------------------------------------------------------- front-end HART (igual que v1)
    ('R1', '100', 'R400', {'1': 'LP', '2': 'P1'}, 'Resistencia 100 Ω 1/4 W 1 % película metálica'),
    ('R2', '100', 'R400', {'1': 'LN', '2': 'N1'}, 'Resistencia 100 Ω 1/4 W 1 % película metálica'),
    ('C1', '2.2uF 100V', 'CFILM', {'1': 'P1', '2': 'LA'}, 'Capacitor de poliéster 2.2 µF ≥100 V (paso 10 o 15 mm)'),
    ('C2', '2.2uF 100V', 'CFILM', {'1': 'N1', '2': 'GND'}, 'Capacitor de poliéster 2.2 µF ≥100 V (paso 10 o 15 mm)'),
    ('R3', '47k', 'R400', {'1': 'LA', '2': 'GND'}, 'Resistencia 47 kΩ 1/4 W'),
    ('D1', '1N4148', 'D300', {'A': 'LA', 'K': 'DM1'}, 'Diodo 1N4148'),
    ('D2', '1N4148', 'D300', {'A': 'DM1', 'K': 'GND'}, 'Diodo 1N4148'),
    ('D3', '1N4148', 'D300', {'A': 'GND', 'K': 'DM2'}, 'Diodo 1N4148'),
    ('D4', '1N4148', 'D300', {'A': 'DM2', 'K': 'LA'}, 'Diodo 1N4148'),
    ('C3', '10nF', 'C200', {'1': 'LA', '2': 'RI'}, 'Capacitor 10 nF cerámico/poliéster 50 V'),
    ('R4', '33k', 'R400', {'1': 'RI', '2': 'INV'}, 'Resistencia 33 kΩ 1/4 W 1 %'),
    ('R5', '100k', 'R400', {'1': 'INV', '2': 'OUTA'}, 'Resistencia 100 kΩ 1/4 W 1 %'),
    ('C4', '390pF', 'C200', {'1': 'INV', '2': 'OUTA'}, 'Capacitor 390 pF cerámico C0G/NP0'),
    ('R6', '1k', 'R400', {'1': 'OUTA', '2': 'ADC'}, 'Resistencia 1 kΩ 1/4 W'),
    ('C5', '10nF', 'C200', {'1': 'ADC', '2': 'GND'}, 'Capacitor 10 nF cerámico 50 V'),
    ('U1', 'MCP6002', 'DIP8', {'1': 'OUTA', '2': 'INV', '3': 'VREF', '4': 'GND', '5': 'S2', '6': 'TXA', '7': 'TXA', '8': '3V3A'},
     'Op-amp dual rail-to-rail MCP6002-I/P (DIP-8) + base DIP-8. Alt.: MCP6022, TLV2372, OPA2340'),
    ('R7', '10k', 'R400', {'1': 'DAC', '2': 'S1'}, 'Resistencia 10 kΩ 1/4 W 1 %'),
    ('R8', '10k', 'R400', {'1': 'S1', '2': 'S2'}, 'Resistencia 10 kΩ 1/4 W 1 %'),
    ('C6', '4.7nF', 'C200', {'1': 'S1', '2': 'TXA'}, 'Capacitor 4.7 nF cerámico C0G o poliéster'),
    ('C7', '2.2nF', 'C200', {'1': 'S2', '2': 'GND'}, 'Capacitor 2.2 nF cerámico C0G o poliéster'),
    ('U2', '74HC4066', 'DIP14', {'1': 'TXA', '2': 'T', '5': 'GND', '6': 'GND', '7': 'GND', '12': 'GND', '13': 'TXEN', '14': '3V3'},
     'Switch analógico cuádruple 74HC4066N (DIP-14) + base DIP-14. NO usar CD4066'),
    ('R9', '100k', 'R400', {'1': 'T', '2': 'TXA'}, 'Resistencia 100 kΩ 1/4 W'),
    ('C8', '10uF', 'CE100', {'+': 'T', '-': 'TC'}, 'Electrolítico 10 µF 16 V (+ hacia U2)'),
    ('R10', '100', 'R400', {'1': 'TC', '2': 'LA'}, 'Resistencia 100 Ω 1/4 W'),
    ('R11', '100k', 'R100', {'1': 'TXEN', '2': 'GND'}, 'Resistencia 100 kΩ 1/4 W, parada (pull-down de TX_EN)'),
    ('R14', '10', 'R400', {'1': '3V3', '2': '3V3A'}, 'Resistencia 10 Ω 1/4 W'),
    ('C11', '47uF', 'CE200', {'+': '3V3A', '-': 'GND'}, 'Electrolítico 47 µF 16 V'),
    ('C12', '100nF', 'C200', {'1': '3V3A', '2': 'GND'}, 'Capacitor 100 nF cerámico (desacoplo U1)'),
    ('C13', '100nF', 'C200', {'1': '3V3', '2': 'GND'}, 'Capacitor 100 nF cerámico (desacoplo U2)'),
    ('R12', '15k', 'R400', {'1': '3V3A', '2': 'VREF'}, 'Resistencia 15 kΩ 1/4 W 1 %'),
    ('R13', '10k', 'R400', {'1': 'VREF', '2': 'GND'}, 'Resistencia 10 kΩ 1/4 W 1 %'),
    ('C9', '10uF', 'CE100', {'+': 'VREF', '-': 'GND'}, 'Electrolítico 10 µF 16 V'),
    ('C10', '100nF', 'C200', {'1': 'VREF', '2': 'GND'}, 'Capacitor 100 nF cerámico'),
    # ---------------------------------------------------------- ESP32 DevKit V1 (30 pines) en zócalo
    ('U3', 'ESP32 DevKit V1', 'ESP32DK',
     {'L4': 'ADC', 'L7': 'TXEN', 'L8': 'DAC', 'L14': 'GND', 'L15': '5V',
      'R2': 'SCL', 'R5': 'SDA', 'R6': 'RLY', 'R7': 'WREN', 'R14': 'GND', 'R15': '3V3',
      'R2b': 'SCL', 'R5b': 'SDA', 'R6b': 'RLY', 'R7b': 'WREN', 'R14b': 'GND', 'R15b': '3V3'},
     'ESP32 DevKit V1 DOIT 30 pines + 2 tiras de pines hembra 1×15 (la derecha va en la fila que coincida: 0.9" o 1.0")'),
    # ---------------------------------------------------------- 5 V y elevador a 24 V
    ('C14', '100uF', 'CE200', {'+': '5V', '-': 'GND'}, 'Electrolítico 100 µF 16 V (entrada del elevador)'),
    ('JP1', 'BOOST', 'HDR2', {'1': '5V', '2': '5VB'}, 'Tira 1×2 macho + puente (jumper). Quitarlo apaga el elevador'),
    ('M1', 'MT3608', 'MT3608', {'IN+': '5VB', 'IN-': 'GND', 'OUT+': 'VB', 'OUT-': 'GND'},
     'Módulo elevador MT3608 (2-24 V -> hasta 28 V). Ajustar a 24.0 V ANTES de conectar; unir con alambre a los 4 pads'),
    ('D7', '1N5819', 'D400', {'A': 'VB', 'K': 'VSUP'}, 'Diodo Schottky 1N5819 (OR del elevador)'),
    ('D8', '1N4007', 'D400', {'A': 'VEXT', 'K': 'VSUP'}, 'Diodo 1N4007 (OR y protección de polaridad de FUENTE EXT)'),
    ('C16', '47uF 50V', 'CE100L', {'+': 'VSUP', '-': 'GND'}, 'Electrolítico 47 µF 50 V (6.3 mm, paso 2.5 mm)'),
    # ---------------------------------------------------------- filtro + limitador de corriente
    ('R15', '2.2k', 'R400', {'1': 'VSUP', '2': 'QF'}, 'Resistencia 2.2 kΩ 1/4 W'),
    ('C17', '47uF 50V', 'CE100L', {'+': 'QF', '-': 'GND'}, 'Electrolítico 47 µF 50 V (filtro del multiplicador de capacitancia)'),
    ('R16', '1k', 'R400', {'1': 'QF', '2': 'QB'}, 'Resistencia 1 kΩ 1/4 W'),
    ('Q1', 'TIP31C', 'TO220V', {'B': 'QB', 'C': 'VSUP', 'E': 'EM'}, 'Transistor NPN TIP31C (TO-220, parado, sin disipador)'),
    ('R17', '22', 'R400', {'1': 'EM', '2': 'VLIM'}, 'Resistencia 22 Ω 1/4 W (fija el límite en ~30 mA)'),
    ('Q2', 'BC547', 'TO92', {'1': 'QB', '2': 'EM', '3': 'VLIM'}, 'Transistor NPN BC547 (TO-92: C-B-E con la cara plana al frente)'),
    ('D5', '1N4148', 'D300', {'A': 'VLIM', 'K': 'VOUT'}, 'Diodo 1N4148 (bloquea voltaje externo hacia Q1)'),
    # ---------------------------------------------------------- relevador de modo
    ('K1', 'HK19F 5V', 'HK19F', {'1': '5V', '16': 'RLC', '4': 'VOUT', '8': 'LPS', '13': 'SHT', '9': 'LN'},
     'Relevador DPDT 5 V HK19F-DC5V-SHG (huella DIP-16: bobina 1-16, COM 4/13, NA 8/9)'),
    ('D6', '1N4148', 'D300', {'A': 'RLC', 'K': '5V'}, 'Diodo 1N4148 (volante de la bobina)'),
    ('Q3', '2N2222A', 'TO92', {'1': 'GND', '2': 'QDB', '3': 'RLC'}, 'Transistor NPN 2N2222A (TO-92: E-B-C con la cara plana al frente)'),
    ('R18', '1k', 'R400', {'1': 'RLY', '2': 'RLYS'}, 'Resistencia 1 kΩ 1/4 W'),
    ('R19', '10k', 'R400', {'1': 'QDB', '2': 'GND'}, 'Resistencia 10 kΩ 1/4 W'),
    ('SW1', 'DIP 2', 'DIPSW2', {'1': 'WREN', '4': 'GND', '2': 'RLYS', '3': 'QDB'},
     'Interruptor DIP de 2 posiciones: 1 = ESCRITURA, 2 = ARMAR 24V'),
    ('R21', '10k', 'R400', {'1': '3V3', '2': 'WREN'}, 'Resistencia 10 kΩ 1/4 W (pull-up de ESCRITURA)'),
    ('LED1', 'Rojo', 'LED3', {'A': 'LEDA', 'K': 'RLC'}, 'LED rojo 3 mm: "24 V EN BORNES"'),
    ('R20', '1k', 'R400', {'1': '5V', '2': 'LEDA'}, 'Resistencia 1 kΩ 1/4 W'),
    # ---------------------------------------------------------- resistencia HART + medición
    ('R22', '240 1/2W', 'R500', {'1': 'LPS', '2': 'LP'}, 'Resistencia 240 Ω 1/2 W 1 % (carga HART del lado LAZO+; con el shunt suman 250 Ω)'),
    ('R23', '10 1%', 'R400', {'1': 'SHT', '2': 'SHG'}, 'Resistencia 10 Ω 1/4 W 1 % metal (shunt de medición de mA)'),
    ('W1', 'puente', 'R100', {'1': 'SHG', '2': 'GND'}, 'Puente de alambre (une el shunt a tierra en UN solo punto)'),
    ('JP2', '4 HILOS', 'HDR2', {'1': 'LPS', '2': 'SHT'}, 'Tira 1×2 macho + puente: SOLO para transmisor de 4 hilos con salida activa (mA+ a LAZO+, mA- a COM)'),
    ('R24', '1k', 'R400', {'1': 'SHT', '2': 'A0'}, 'Resistencia 1 kΩ 1/4 W'),
    ('R25', '1k', 'R400', {'1': 'SHG', '2': 'A1'}, 'Resistencia 1 kΩ 1/4 W'),
    ('C18', '100nF', 'C200', {'1': 'A0', '2': 'A1'}, 'Capacitor 100 nF cerámico'),
    ('R26', '4.7M', 'R400', {'1': 'LP', '2': 'A3'}, 'Resistencia 4.7 MΩ 1/4 W (LAZO+ -> AIN3)'),
    ('R27', '100k', 'R400', {'1': 'A3', '2': 'GND'}, 'Resistencia 100 kΩ 1/4 W 1 %'),
    ('R28', '4.7M', 'R400', {'1': 'LN', '2': 'A2'}, 'Resistencia 4.7 MΩ 1/4 W (LAZO- -> AIN2)'),
    ('R29', '100k', 'R400', {'1': 'A2', '2': 'GND'}, 'Resistencia 100 kΩ 1/4 W 1 %'),
    ('C19', '100nF', 'C200', {'1': 'A3', '2': 'GND'}, 'Capacitor 100 nF cerámico'),
    ('C20', '100nF', 'C200', {'1': 'A2', '2': 'GND'}, 'Capacitor 100 nF cerámico'),
    ('U4', 'ADS1115', 'ADS1115M', {'1': '3V3', '2': 'GND', '3': 'SCL', '4': 'SDA', '5': 'GND',
                                   '7': 'A0', '8': 'A1', '9': 'A2', '10': 'A3'},
     'Módulo ADC ADS1115 16 bits I2C (VDD GND SCL SDA ADDR ALRT A0 A1 A2 A3), con tira de pines'),
    # ---------------------------------------------------------- puntos de prueba
    ('TP1', 'ADC', 'TP', {'1': 'ADC'}, 'Punto de prueba (alambre en lazo)'),
    ('TP2', 'T', 'TP', {'1': 'T'}, 'Punto de prueba'),
    ('TP3', 'VREF', 'TP', {'1': 'VREF'}, 'Punto de prueba'),
    ('TP4', 'GND', 'TP', {'1': 'GND'}, 'Punto de prueba'),
    ('TP5', 'LOOP_A', 'TP', {'1': 'LA'}, 'Punto de prueba'),
    ('TP6', '24V', 'TP', {'1': 'VSUP'}, 'Punto de prueba'),
    ('TP7', '5V', 'TP', {'1': '5V'}, 'Punto de prueba'),
]

# Nombre legible de cada red (para docs y vista de serigrafía)
NET_NAMES = {'LP': 'LAZO+', 'LN': 'LAZO-', 'LA': 'LOOP_A', 'ADC': 'ADC_RX', 'DAC': 'DAC_TX', 'TXEN': 'TX_EN',
             'VSUP': '+24V', 'VEXT': 'FUENTE EXT', 'WREN': 'ESCRITURA', 'RLY': 'RELE'}

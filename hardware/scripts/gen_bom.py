"""gen_bom.py — Lista de materiales v2 (BOM.csv detallada + BOM_resumen.md agrupada)."""
import csv
from collections import OrderedDict
from netlist import PARTS

# Precio aproximado unitario en MXN (menudeo en México, nov-2026; varía mucho por tienda)
PRICE_FP = {'R400': 1.0, 'R100': 1.0, 'R500': 3.0, 'D300': 1.0, 'D400': 2.0, 'C200': 2.0, 'CE100': 3.0,
            'CE200': 4.0, 'CE100L': 4.0, 'CFILM': 15.0, 'DIP8': 30.0, 'DIP14': 15.0, 'TERM2': 8.0, 'TP': 0.0,
            'HDR2': 2.0, 'TO92': 3.0, 'TO220V': 10.0, 'HK19F': 25.0, 'DIPSW2': 10.0, 'LED3': 2.0,
            'MT3608': 35.0, 'ADS1115M': 120.0, 'ESP32DK': 0.0}
PRICE_REF = {'W1': 0.0}
FP_TXT = {'R400': 'axial 0.4"', 'R100': 'parada 0.1"', 'R500': 'axial 0.5" (½ W)', 'D300': 'axial 0.3"',
          'D400': 'axial 0.4"', 'C200': 'radial 5.08 mm', 'CE100': 'radial 2.54 mm', 'CE200': 'radial (doblar a 5.08 mm)',
          'CE100L': 'radial 2.54 mm, 6.3 mm diám.', 'CFILM': 'radial 10 o 15 mm', 'DIP8': 'DIP-8 + base',
          'DIP14': 'DIP-14 + base', 'TERM2': 'bornera 5.08 mm', 'TP': 'pad 1.0 mm', 'HDR2': '1×2 2.54 mm + puente',
          'TO92': 'TO-92', 'TO220V': 'TO-220 vertical', 'HK19F': 'DIP-16 (8 pines)', 'DIPSW2': 'DIP 2 posiciones',
          'LED3': 'LED 3 mm', 'MT3608': 'módulo, 4 pads', 'ADS1115M': 'módulo, tira 1×10', 'ESP32DK': '2 tiras hembra 1×15'}

with open('../BOM.csv', 'w', newline='', encoding='utf-8') as f:
    w = csv.writer(f)
    w.writerow(['Referencia', 'Valor', 'Huella', 'Descripción'])
    for (ref, val, fp, pins, desc) in PARTS:
        w.writerow([ref, val, FP_TXT[fp], desc])

groups = OrderedDict()
for (ref, val, fp, pins, desc) in PARTS:
    if fp == 'TP': continue
    key = (val, desc)
    groups.setdefault(key, {'refs': [], 'fp': fp})['refs'].append(ref)
lines = ['| Cant. | Referencias | Valor | Descripción | Aprox. MXN c/u |', '|---|---|---|---|---|']
total = 0.0
for (val, desc), g in groups.items():
    q = len(g['refs']); p = PRICE_REF.get(g['refs'][0], PRICE_FP[g['fp']]); total += q * p
    lines.append(f"| {q} | {', '.join(g['refs'])} | {val} | {desc} | {p:.0f} |" if p else
                 f"| {q} | {', '.join(g['refs'])} | {val} | {desc} | (ver abajo) |")
extra = [('1', 'ESP32 DevKit V1 DOIT de 30 pines (WROOM-32, DAC en GPIO25). Mide la separación de sus filas: 0.9" o 1.0"', 150),
         ('2', 'Tira de pines hembra 1×15 (para el ESP32) + 1 tira hembra 1×10 (ADS1115)', 8),
         ('1', 'Tira de pines macho 1×40 (JP1, JP2) + 2 puentes (jumpers) de 2.54 mm', 10),
         ('1', 'Base DIP-8 + base DIP-14 (torneadas de preferencia)', 8),
         ('1', 'Baquelita (placa fenólica) de una cara 15 × 15 cm (o 15 × 20 cm)', 50),
         ('1', 'Cloruro férrico (o persulfato) ~250 ml', 45),
         ('1', 'Alambre rígido calibre 22–24 para los puentes A1…An, W1 y las patas del MT3608 (1 m)', 10),
         ('2', 'Caimanes o puntas tipo gancho (rojo/negro) para los bornes', 15),
         ('1', 'Power bank USB 5 V / 1 A o más, y cable USB para el ESP32 (probablemente ya los tienes)', 0)]
lines.append('')
lines.append('| Cant. | Otros materiales | Aprox. MXN c/u |')
lines.append('|---|---|---|')
for q, d, p in extra:
    lines.append(f'| {q} | {d} | {p} |'); total += int(q) * p
lines.append('')
lines.append(f'**Total aproximado: ~{total:.0f} MXN** (precios de menudeo aproximados y variables; los módulos ESP32, '
             'ADS1115 y MT3608 son lo más caro). Para comparar: un módem HART USB genérico cuesta ~US$170–320 y '
             'uno de marca ~US$450 o más, sin fuente de lazo ni resistencia integradas.')
lines.append('')
lines.append('Sustituciones válidas: U1 = MCP6022 / TLV2372 / OPA2340 (DIP-8, rail-to-rail, 3.3 V). '
             'U2 = 74HC4066 de cualquier marca (NO CD4066). K1 = cualquier relevador DPDT de 5 V con pinout '
             'tipo G5V-2 / HK19F (bobina 1-16, comunes 4/13, NA 8/9). Q1 = TIP31A/B o TIP41C (NO un Darlington como '
             'TIP120/122: cambia la caída y el límite). Q3 = PN2222A o BC547 (¡revisa el pinout!). C1/C2 pueden ser electrolíticos NO '
             'polarizados de 10 µF 50 V. R23 debe ser de 1 % (de ella depende la medición de mA).')
open('../BOM_resumen.md', 'w', encoding='utf-8').write('# Lista de materiales — Comunicador HART DIY v2 (todo en uno)\n\n' + '\n'.join(lines) + '\n')
print('total', total)

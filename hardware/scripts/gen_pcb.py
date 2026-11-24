"""
gen_pcb.py — Rutea y verifica la PCB de una cara v2 "todo en uno"
(ESP32 + front-end HART + 24 V con limitador + relevador + ADS1115).
  python gen_pcb.py            reproduce la placa final (place_final.json + BEST_ORDER)
  python gen_pcb.py 12         prueba 12 órdenes de ruteo y se queda con la mejor
Luego: python render_pcb.py && python gen_planos_pdf.py
"""
import sys, math, random, pickle, json
import copy
from pcb_lib import Board, G, gnd_pour, route_ripup, connect_gnd_islands, fix_gnd_islands, _rip, _blockers
from netlist import PARTS

W, H = 58, 46                     # 147.3 x 116.8 mm: cabe en baquelita de 15 x 15 cm
HOLES = [(4.0, 4.0, 3.2), (W * G - 4.0, 4.0, 3.2), (4.0, H * G - 4.0, 3.2), (W * G - 4.0, H * G - 4.0, 3.2)]

PLACE = {
    'U3': (24, 21, 0), 'J1': (30, 2, 90), 'K1': (45, 6, 90), 'U4': (36, 14, 0), 'M1': (40, 31, 0), 'J3': (56, 24, 180),
    # ---- front-end (mitad izquierda)
    'R1': (16, 3, 0), 'C1': (9, 3, 0), 'R2': (16, 6, 0), 'C2': (9, 6, 0),
    'D1': (3, 9, 0), 'D2': (7, 9, 0), 'D4': (6, 10, 180), 'D3': (10, 10, 180), 'R3': (12, 9, 0), 'TP5': (2, 12, 0),
    'C3': (3, 14, 0), 'R4': (6, 14, 0), 'U1': (12, 16, 0), 'R5': (6, 12, 0), 'C4': (7, 16, 0),
    'R6': (17, 20, 0), 'C5': (22, 21, 90), 'TP1': (21, 24, 0),
    'R14': (13, 12, 0), 'C11': (17, 14, 0), 'C12': (17, 16, 0),
    'R12': (5, 19, 0), 'R13': (5, 20, 0), 'C9': (3, 22, 0), 'C10': (6, 22, 0), 'TP3': (2, 19, 0),
    'R7': (22, 28, 180), 'R8': (18, 26, 180), 'C6': (16, 23, 0), 'C7': (13, 26, 0),
    'U2': (12, 28, 0), 'R9': (9, 28, 90), 'C8': (6, 33, 0), 'R10': (3, 30, 90),
    'R11': (20, 30, 90), 'C13': (17, 28, 0), 'TP2': (9, 34, 0), 'TP4': (20, 36, 0),
    # ---- mitad derecha: relevador, medición, DIP, potencia
    'D6': (47, 9, 270), 'LED1': (48, 10, 0), 'R20': (49, 4, 90),
    'JP2': (36, 8, 0), 'R22': (41, 10, 180), 'R23': (36, 11, 0), 'W1': (41, 11, 0),
    'R24': (37, 12, 0), 'R25': (41, 12, 0), 'C18': (45, 12, 0),
    'R26': (50, 12, 0), 'R28': (50, 13, 0), 'R27': (48, 15, 90), 'R29': (49, 15, 90), 'C19': (51, 15, 90), 'C20': (52, 15, 90),
    'SW1': (37, 23, 0), 'R18': (36, 27, 0), 'R19': (41, 26, 0), 'Q3': (44, 24, 0), 'R21': (36, 21, 0),
    'JP1': (36, 32, 0), 'C14': (36, 35, 0),
    'D7': (51, 27, 180), 'D8': (52, 24, 180), 'C16': (47, 25, 0),
    'R15': (46, 22, 0), 'C17': (51, 21, 0), 'R16': (47, 20, 0),
    'Q1': (53, 19, 0), 'R17': (54, 16, 90), 'Q2': (51, 17, 0), 'D5': (56, 12, 270),
    'TP6': (48, 28, 0), 'TP7': (36, 29, 0),
}

BEST_ORDER = ["A2", "RLY", "LEDA", "VSUP", "EM", "VLIM", "3V3", "A0", "QF", "RI", "TC", "SCL", "RLC", "LPS", "RLYS", "ADC", "A1", "SHT", "OUTA", "DM2", "VOUT", "VREF", "N1", "S1", "LA", "TXA", "WREN", "LN", "SHG", "VB", "T", "TXEN", "5V", "SDA", "DAC", "QB", "5VB", "QDB", "S2", "A3", "INV", "LP", "P1", "VEXT", "DM1", "3V3A"]

import os
_HERE = os.path.dirname(os.path.abspath(__file__))
_PF = os.environ.get('PLACE') or os.path.join(_HERE, 'place_final.json')
if os.path.exists(_PF):                          # colocación final (recocido simulado, sa_place.py)
    PLACE = {k: tuple(v) for k, v in json.load(open(_PF)).items()}

def build():
    b = Board(W, H, HOLES)
    b.widths = {'GND': 1.3, '3V3': 1.0, '3V3A': 1.0, '5V': 1.2, '5VB': 1.2, 'VB': 1.0, 'VSUP': 1.0, 'VEXT': 1.0,
                'VOUT': 1.0, 'LP': 1.0, 'LN': 1.0, 'LPS': 1.0, 'SHT': 1.0, 'SHG': 1.0, 'EM': 1.0, 'VLIM': 1.0}
    for (ref, val, fp, pins, desc) in PARTS:
        x, y, r = PLACE[ref]
        b.place(ref, fp, x, y, r, pins, val)
    return b

GND_FIRST = os.environ.get('GND_FIRST', '0') == '1'

JMODE = os.environ.get('JMODE', '0')    # 0 = arrancar y re-rutear con puentes (el que dio la placa final); 2 = experimental

def reduce_jumpers(b, rounds=2):
    """Intenta quitar cada puente: re-rutea su red sin puentes (y si hace falta, arranca
    las redes que estorban y las vuelve a rutear). Solo acepta si baja el total."""
    for _ in range(rounds):
        improved = False
        for net in list(dict.fromkeys(j[0] for j in b.jumpers if j[0] != 'GND')):
            before = len(b.jumpers)
            snap = copy.deepcopy(b)
            _rip(b, net)
            if b.route_net(net, allow_jumpers=False) and len(b.jumpers) < before:
                improved = True; continue
            b = snap; snap = copy.deepcopy(b)
            bl = _blockers(b, net) - {'GND'}
            for x in bl: _rip(b, x)
            _rip(b, net)
            ok = b.route_net(net, allow_jumpers=False)
            for x in sorted(bl, key=lambda n: sum(1 for p in b.pads if p.net == n)):
                ok = b.route_net(x, allow_jumpers=True) and ok
            if ok and len(b.jumpers) < before:
                improved = True
            else:
                b = snap
        if not improved: break
    return b

def route_all(order, allow_jumpers=True):
    b = build(); b.build_grid()
    if JMODE == '2' and 'GND' not in order:
        fails = route_ripup(b, order, max_iter=80, allow_jumpers=False)
        if fails:
            fails = route_ripup(b, fails, max_iter=40, allow_jumpers=True)
        if not fails:
            b = reduce_jumpers(b)
    elif GND_FIRST and 'GND' not in order:
        # GND primero como árbol de pistas (protegida); luego el resto con arrancar-y-re-rutear
        gfail = [] if b.route_net('GND', allow_jumpers=allow_jumpers) else ['GND']
        fails = gfail + route_ripup(b, order, max_iter=60, allow_jumpers=allow_jumpers, protect=('GND',))
    else:
        fails = route_ripup(b, order, max_iter=60, allow_jumpers=allow_jumpers)
    length = sum(math.dist(a, c) for (_, a, c, _) in b.tracks)
    return b, fails, length

def save(b, path='../pcb_ruteada.json'):
    data = {'W': b.W, 'H': b.H, 'grid_mm': G, 'holes': b.holes, 'parts': b.parts,
            'pads': [dict(ref=p.ref, pin=p.pin, net=p.net, gx=p.gx, gy=p.gy, shape=list(p.shape), drill=p.drill) for p in b.pads],
            'tracks': [dict(net=n, a=list(a), b=list(c), w=w) for (n, a, c, w) in b.tracks],
            'jumpers': [dict(net=n, a=list(a), b=list(c)) for (n, a, c) in b.jumpers]}
    json.dump(data, open(path, 'w'), indent=1)

if __name__ == '__main__':
    b0 = build()
    seen = {}
    for p in b0.pads:
        k = (p.gx, p.gy)
        if k in seen: print('PADS EMPALMADOS', p.ref, p.pin, 'con', seen[k])
        seen[k] = f'{p.ref}.{p.pin}'
    nets = sorted({p.net for p in b0.pads if p.net})
    POUR = os.environ.get('POUR', '1') == '1'          # GND como plano de tierra (no se rutea con pistas)
    route_nets = [n for n in nets if not (POUR and n == 'GND')]
    trials = int(sys.argv[1]) if len(sys.argv) > 1 else 1
    best = None
    rng = random.Random(int(os.environ.get('SEED', '1')))
    base = sorted(route_nets, key=lambda n: (n == 'GND', sum(1 for p in b0.pads if p.net == n)))
    only = int(os.environ['ONLY_TRIAL']) if os.environ.get('ONLY_TRIAL') else None
    if only is not None: trials = only + 1
    for t in range(trials):
        if t == 0: order = [n for n in BEST_ORDER if n in route_nets] if BEST_ORDER else base[:]
        else: order = rng.sample(base, len(base))
        if t > 0 and rng.random() < 0.6 and 'GND' in order:
            order.remove('GND'); order.append('GND')
        if only is not None and t != only: continue
        b, fails, L = route_all(order)
        nviol = len(b.drc()[0]) if not fails else 99
        islas = 0
        if POUR and not fails:
            islas, _, _ = connect_gnd_islands(b)
            if islas:
                islas, b = fix_gnd_islands(b)
            nviol = len(b.drc()[0])
            L = sum(math.dist(a_, c_) for (_, a_, c_, _) in b.tracks)
        score = (len(fails), nviol, islas, len(b.jumpers), L)
        if best is None or score < best[0]:
            best = (score, b, order)
            print(f'intento {t}: fallas={fails} puentes={len(b.jumpers)} islas_GND={islas} viol={nviol} largo={L:.0f}', flush=True)
    score, b, order = best
    viol, gap = b.drc()
    print('MEJOR:', score, '\norden:', order)
    print('DRC violaciones:', len(viol), ' separación mínima %.2f mm' % gap)
    for v in viol[:20]: print('  ', v)
    try:
        prob = b.connectivity(route_nets)
        print('Conectividad:', 'OK' if not prob else prob)
    except KeyError as e:
        print('Conectividad: no evaluable', e)
    print('Puentes:', b.jumpers)
    print('Cuerpos que se enciman:', b.body_overlaps())
    OUT = os.environ.get('OUT', '../pcb_ruteada.json')
    pickle.dump(b, open(os.environ.get('PKL', '/tmp/pcb.pkl'), 'wb'))
    from export_pcb import export
    print('verificación final:', export(b, OUT, route_nets))
    print('guardado', OUT)

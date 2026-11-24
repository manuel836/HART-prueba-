"""
render_pcb.py — Láminas de la PCB v2 a partir de ../pcb_ruteada.json (ver export_pcb.py):
  ../pcb_cobre_1a1.svg/.pdf/.png  cobre a escala 1:1 para planchado (carta vertical)
  ../pcb_montaje.svg/.pdf/.png    vista de componentes (lado de arriba), escala 1.4:1
"""
import json
import cairosvg
from shapely import wkt
from pcb_lib import FOOTPRINTS, rot_xy, poly_to_svg_path
from netlist import PARTS

D = json.load(open('../pcb_ruteada.json'))
G = D['grid_mm']; W = D['W'] * G; H = D['H'] * G
POUR = wkt.loads(D['pour_wkt']) if D.get('pour_wkt') else None
TXT = D.get('text')
ST = D.get('stats', {})
NJ = len(D['jumpers'])
FONT = "DejaVu Sans, Arial, sans-serif"
VALUES = {ref: val for (ref, val, fp, pins, desc) in PARTS}
HOLE = {0.8: 0.6, 0.9: 0.6, 1.0: 0.7, 1.1: 0.7, 1.3: 0.9}

def pad_svg(p, ox, oy, s=1.0, fill='black', hole='white', with_hole=True):
    x = ox + p['gx'] * G * s; y = oy + p['gy'] * G * s
    sh = p['shape']; out = []
    if sh[0] == 'round':
        out.append(f'<circle cx="{x:.3f}" cy="{y:.3f}" r="{sh[1]/2*s:.3f}" fill="{fill}"/>')
    elif sh[0] == 'square':
        a = sh[1] * s
        out.append(f'<rect x="{x-a/2:.3f}" y="{y-a/2:.3f}" width="{a:.3f}" height="{a:.3f}" fill="{fill}"/>')
    else:
        w, h = sh[1] * s, sh[2] * s; r = min(w, h) / 2
        out.append(f'<rect x="{x-w/2:.3f}" y="{y-h/2:.3f}" width="{w:.3f}" height="{h:.3f}" rx="{r:.3f}" fill="{fill}"/>')
    if with_hole:
        hd = HOLE.get(p['drill'], 0.6) * s
        out.append(f'<circle cx="{x:.3f}" cy="{y:.3f}" r="{hd/2:.3f}" fill="{hole}"/>')
    return '\n'.join(out)

def copper(ox, oy, s=1.0, color='black', hole='white', text=True, pour=True):
    out = []
    if pour and POUR is not None:
        out.append(f'<path d="{poly_to_svg_path(POUR, ox, oy, s)}" fill="{color}" fill-rule="evenodd"/>')
    for t in D['tracks']:
        (x1, y1), (x2, y2) = t['a'], t['b']
        out.append(f'<line x1="{ox+x1*G*s:.3f}" y1="{oy+y1*G*s:.3f}" x2="{ox+x2*G*s:.3f}" y2="{oy+y2*G*s:.3f}" '
                   f'stroke="{color}" stroke-width="{t["w"]*s:.3f}" stroke-linecap="round"/>')
    for p in D['pads']:
        out.append(pad_svg(p, ox, oy, s, color, hole))
    for (hx, hy, hd) in D['holes']:
        cx, cy = ox + hx * s, oy + hy * s
        out.append(f'<circle cx="{cx:.3f}" cy="{cy:.3f}" r="{hd/2*s:.3f}" fill="{hole}" stroke="{color}" stroke-width="{0.25*s:.3f}"/>')
        out.append(f'<circle cx="{cx:.3f}" cy="{cy:.3f}" r="{0.35*s:.3f}" fill="{color}"/>')
    if text and TXT:
        # texto en cobre en espejo: se lee al derecho mirando el lado del cobre
        tx = ox + (TXT['x'] + TXT['w']) * s; ty = oy + (TXT['y'] + TXT['h'] * 0.82) * s
        out.append(f'<g transform="translate({tx:.3f},{ty:.3f}) scale(-1,1)">'
                   f'<text x="0" y="0" font-family="{FONT}" font-weight="bold" font-size="{TXT["size"]*s:.2f}" '
                   f'textLength="{TXT["w"]*0.97*s:.2f}" fill="{color}">{TXT["s"]}</text></g>')
    return '\n'.join(out)

def outline(ox, oy, s=1.0, color='black', sw=0.2):
    return f'<rect x="{ox:.3f}" y="{oy:.3f}" width="{W*s:.3f}" height="{H*s:.3f}" fill="none" stroke="{color}" stroke-width="{sw}"/>'

def crop_marks(ox, oy, L=4):
    m = []
    for (cx, cy, dx, dy) in ((ox, oy, -1, -1), (ox + W, oy, 1, -1), (ox, oy + H, -1, 1), (ox + W, oy + H, 1, 1)):
        m.append(f'<line x1="{cx+dx*1:.2f}" y1="{cy:.2f}" x2="{cx+dx*(1+L):.2f}" y2="{cy:.2f}" stroke="black" stroke-width="0.15"/>')
        m.append(f'<line x1="{cx:.2f}" y1="{cy+dy*1:.2f}" x2="{cx:.2f}" y2="{cy+dy*(1+L):.2f}" stroke="black" stroke-width="0.15"/>')
    return '\n'.join(m)

def scale_bar(x, y):
    out = [f'<line x1="{x}" y1="{y}" x2="{x+50}" y2="{y}" stroke="black" stroke-width="0.3"/>']
    for i in range(0, 51, 5):
        h = 2.5 if i % 10 == 0 else 1.5
        out.append(f'<line x1="{x+i}" y1="{y}" x2="{x+i}" y2="{y-h}" stroke="black" stroke-width="0.25"/>')
        if i % 10 == 0:
            out.append(f'<text x="{x+i}" y="{y+3.2}" font-family="{FONT}" font-size="2.4" text-anchor="middle">{i}</text>')
    out.append(f'<text x="{x+53}" y="{y+0.8}" font-family="{FONT}" font-size="2.6">mm: debe medir exactamente 50 mm</text>')
    return '\n'.join(out)

def wrap(txt, n):
    out, cur = [], ''
    for w in txt.split(' '):
        if len(cur) + len(w) + 1 > n and cur:
            out.append(cur); cur = w
        else:
            cur = (cur + ' ' + w).strip()
    if cur: out.append(cur)
    return out

def T(x, y, txt, size=3.0, anchor='middle', weight='bold', color='black', rot=0):
    tr = f' transform="rotate({rot} {x:.2f} {y:.2f})"' if rot else ''
    return (f'<text x="{x:.2f}" y="{y:.2f}" font-family="{FONT}" font-size="{size}" font-weight="{weight}" '
            f'text-anchor="{anchor}" fill="{color}"{tr}>{txt}</text>')

# ============================ Lámina de cobre 1:1 (carta vertical) ============================
PW, PH = 215.9, 279.4
ox, oy = (PW - W) / 2, 40.0
svg = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{PW}mm" height="{PH}mm" viewBox="0 0 {PW} {PH}">',
       f'<rect width="{PW}" height="{PH}" fill="white"/>',
       T(PW / 2, 13, 'Comunicador HART DIY v2.0 (todo en uno): COBRE para planchado, escala 1:1', 4.6),
       T(PW / 2, 20, 'Imprime en LÁSER (o saca fotocopia láser) a tamaño real: 100 %, sin "ajustar a página". '
                     f'Tarjeta {W:.1f} × {H:.1f} mm (baquelita de 15 × 15 cm).', 2.9, weight='normal'),
       T(PW / 2, 25, 'NO la espejes: el texto "HART DIY v2.0" se ve AL REVÉS en el papel y queda al derecho en el cobre.',
         2.9, weight='normal'),
       T(ox, oy - 4, 'Vista desde los componentes (rayos X); el cobre va abajo', 2.7, anchor='start', weight='normal'),
       copper(ox, oy), outline(ox, oy, sw=0.15), crop_marks(ox, oy)]
yb = oy + H + 16
svg.append(scale_bar(ox, yb))
notes = [
    'Barrenos (el punto blanco es la guía): 0.8 mm componentes chicos · 0.9 mm C1/C2, K1, R22 · '
    '1.0 mm tiras ESP32/ADS1115, JP1/JP2, D7/D8, TP',
    '1.1 mm MT3608 y Q1 · 1.3 mm borneras J1/J3 · 3.2 mm las 4 esquinas. El área negra grande es el plano de tierra (GND).',
    f'Pistas de 0.9–1.3 mm; separación mínima {ST.get("min_gap_mm", 0.5):.2f} mm (DRC verificado, 0 violaciones). '
    f'{NJ} puentes de alambre del lado de componentes (ver montaje).',
    'Revisa la escala con la regla antes de planchar. Imprime 2 copias por si falla la primera.']
yy = yb + 10
for n in notes:
    for ln in wrap(n, 100):
        svg.append(T(ox, yy, ln, 2.6, anchor='start', weight='normal')); yy += 4.4
    yy += 1.0
svg.append('</svg>')
open('../pcb_cobre_1a1.svg', 'w').write('\n'.join(svg))
cairosvg.svg2pdf(url='../pcb_cobre_1a1.svg', write_to='../pcb_cobre_1a1.pdf')
cairosvg.svg2png(url='../pcb_cobre_1a1.svg', write_to='../pcb_cobre_1a1.png', output_width=1700, background_color='white')

# ===================== Lámina de montaje (carta horizontal, escala 1.4:1) =====================
S = 1.4
PW2, PH2 = 279.4, 215.9
ox2 = (PW2 - W * S) / 2; oy2 = 21.0
def g2(x, y): return ox2 + x * G * S, oy2 + y * G * S
out = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{PW2}mm" height="{PH2}mm" viewBox="0 0 {PW2} {PH2}">',
       f'<rect width="{PW2}" height="{PH2}" fill="white"/>',
       T(PW2 / 2, 9.5, 'Comunicador HART DIY v2.0: MONTAJE (vista del lado de componentes, escala 1.4:1)', 4.6),
       T(PW2 / 2, 15.5, f'Gris = cobre visto a través de la placa. Rojo = {NJ} puentes de alambre (A1…A{NJ}): van primero, del lado de componentes.',
         2.8, weight='normal'),
       f'<rect x="{ox2}" y="{oy2}" width="{W*S}" height="{H*S}" fill="#f6f3ea" stroke="black" stroke-width="0.4"/>',
       copper(ox2, oy2, S, color='#cfcfcf', hole='#f6f3ea', text=False)]
BODY = 'fill="none" stroke="black" stroke-width="0.4"'
BODYF = 'fill="#ffffff" fill-opacity="0.55" stroke="black" stroke-width="0.4"'

LBL = []
def text_box(x, y, txt, size, anchor):
    w = len(txt) * size * 0.6; h = size
    x0 = x - w / 2 if anchor == 'middle' else (x if anchor == 'start' else x - w)
    return (x0, y - h * 0.8, x0 + w, y + h * 0.25)
def free(bx):
    for b in LBL:
        if bx[0] < b[2] and b[0] < bx[2] and bx[1] < b[3] and b[1] < bx[3]: return False
    return bx[0] > 2 and bx[2] < PW2 - 2 and bx[1] > oy2 - 4 and bx[3] < oy2 + H * S + 6
def place(cands, txt, size, weight='bold', color='black'):
    for (x, y, anc) in cands:
        bx = text_box(x, y, txt, size, anc)
        if free(bx):
            LBL.append(bx); return T(x, y, txt, size, anc, weight, color)
    x, y, anc = cands[0]; LBL.append(text_box(x, y, txt, size, anc))
    return T(x, y, txt, size, anc, weight, color)

pads_by_ref = {}
for p in D['pads']: pads_by_ref.setdefault(p['ref'], []).append(p)
for p in D['pads']:
    X, Y = g2(p['gx'], p['gy']); LBL.append((X - 1.6, Y - 1.6, X + 1.6, Y + 1.6))

def body_box(ref, d):
    b = FOOTPRINTS[d['fp']]['body']
    if b is None: return None
    if b[0] == 'circle':
        x0, y0, x1, y1 = b[1] - b[3], b[2] - b[3], b[1] + b[3], b[2] + b[3]
    else:
        x0, y0, x1, y1 = b[1], b[2], b[3], b[4]
    pts = [rot_xy(x, y, d['rot']) for x, y in ((x0, y0), (x1, y1))]
    xs = sorted(d['gx'] + q[0] for q in pts); ys = sorted(d['gy'] + q[1] for q in pts)
    (X0, Y0), (X1, Y1) = g2(xs[0], ys[0]), g2(xs[1], ys[1])
    return X0, Y0, X1, Y1

def rect(b, style=BODY, rx=0.0):
    X0, Y0, X1, Y1 = b
    return f'<rect x="{X0:.2f}" y="{Y0:.2f}" width="{X1-X0:.2f}" height="{Y1-Y0:.2f}" rx="{rx:.2f}" {style}/>'

def lp(d, x, y):
    rx, ry = rot_xy(x, y, d['rot']); return g2(d['gx'] + rx, d['gy'] + ry)

def pin(ref, name):
    return [p for p in pads_by_ref[ref] if p['pin'] == name][0]

def around(b, txt, size):
    X0, Y0, X1, Y1 = b; cx, cy = (X0 + X1) / 2, (Y0 + Y1) / 2
    return [(cx, Y0 - 0.9, 'middle'), (cx, Y1 + size + 0.3, 'middle'), (X1 + 0.9, cy + size * 0.35, 'start'),
            (X0 - 0.9, cy + size * 0.35, 'end'), (X1 + 0.9, Y0 + size, 'start'), (X0 - 0.9, Y1, 'end')]

PRIO = {'ESP32DK': 0, 'ADS1115M': 0, 'MT3608': 0, 'HK19F': 0, 'DIP8': 0, 'DIP14': 0, 'TERM2': 0, 'CFILM': 0,
        'TO220V': 1, 'DIPSW2': 1, 'HDR2': 1, 'CE100': 2, 'CE200': 2, 'CE100L': 2, 'TO92': 2, 'LED3': 2,
        'R500': 3, 'R400': 3, 'D300': 3, 'D400': 3, 'C200': 3, 'R100': 4, 'TP': 5}
ESP_L = ['EN', 'VP', 'VN', 'D34', 'D35', 'D32', 'D33', 'D25', 'D26', 'D27', 'D14', 'D12', 'D13', 'GND', 'VIN']
ESP_R = ['D23', 'D22', 'TX0', 'RX0', 'D21', 'D19', 'D18', 'D5', 'TX2', 'RX2', 'D4', 'D2', 'D15', 'GND', '3V3']
ADS = {'1': 'VDD', '2': 'GND', '3': 'SCL', '4': 'SDA', '5': 'ADDR', '6': 'ALRT', '7': 'A0', '8': 'A1', '9': 'A2', '10': 'A3'}
TERM = {'J1': ('LAZO+', 'LAZO−'), 'J3': ('FUENTE +', 'COM −')}
HDR = {'JP1': 'BOOST', 'JP2': '4 HILOS'}
TO92PIN = {'Q2': ('C', 'B', 'E'), 'Q3': ('E', 'B', 'C')}

# primero los cuerpos grandes ocupan su lugar (para que las etiquetas no los pisen)
for ref, d in D['parts'].items():
    if d['fp'] in ('ESP32DK', 'ADS1115M', 'MT3608', 'HK19F', 'DIP8', 'DIP14', 'CFILM', 'TERM2', 'TO220V'):
        b = body_box(ref, d)
        if b: LBL.append(b)

for ref, d in sorted(D['parts'].items(), key=lambda kv: PRIO.get(kv[1]['fp'], 6)):
    fp = d['fp']; ps = pads_by_ref.get(ref, []); val = VALUES.get(ref, '')
    b = body_box(ref, d)
    xs = [p['gx'] for p in ps]; ys = [p['gy'] for p in ps]
    CX, CY = g2((min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2)
    horiz = (max(xs) - min(xs)) >= (max(ys) - min(ys))
    if fp == 'ESP32DK':
        out.append(rect(b, BODYF, 1.5))
        X0, Y0, X1, Y1 = b
        out.append(T((X0 + X1) / 2, Y0 + 3.6, 'antena', 2.2, weight='normal', color='#555'))
        out.append(T((X0 + X1) / 2, Y0 + 8.3, 'U3  ESP32 DevKit V1', 3.2))
        out.append(T((X0 + X1) / 2, Y1 - 1.5, 'USB  ⇣  power bank', 2.6, color='#1a5fb4'))
        KEY = {'EN', 'D34', 'D33', 'D25', 'GND', 'VIN', 'D22', 'D21', 'D19', 'D18', '3V3', 'D23'}
        for i, nm in enumerate(ESP_L):
            if nm not in KEY: continue
            p = pin(ref, f'L{i + 1}'); X, Y = g2(p['gx'], p['gy'])
            out.append(T(X - 2.0, Y + 0.8, nm, 2.0, anchor='end', weight='bold', color='#1a5fb4'))
        for i, nm in enumerate(ESP_R):
            if nm not in KEY: continue
            p = pin(ref, f'R{i + 1}b'); X, Y = g2(p['gx'], p['gy'])
            out.append(T(X + 2.0, Y + 0.8, nm, 2.0, anchor='start', weight='bold', color='#1a5fb4'))
        p = pin(ref, 'R1'); X, Y = g2(p['gx'], p['gy']); q = pin(ref, 'R1b'); X2, _ = g2(q['gx'], q['gy'])
        out.append(T((X + X2) / 2, Y0 + 1.2 if Y0 + 1.2 < Y - 2 else Y - 2.2, '0.9"  1.0"', 1.8, weight='normal', color='#b22'))
        continue
    if fp == 'ADS1115M':
        out.append(rect(b, BODYF, 0.8))
        X0, Y0, X1, Y1 = b
        out.append(T((X0 + X1) / 2, (Y0 + Y1) / 2 + 1.0, 'U4  módulo ADS1115', 3.0))
        for p in ps:
            X, Y = g2(p['gx'], p['gy'])
            out.append(T(X + 0.7, Y + 2.4, ADS[p['pin']], 1.8, anchor='start', weight='normal', color='#333', rot=90))
        continue
    if fp == 'MT3608':
        out.append(rect(b, BODYF, 0.8))
        X0, Y0, X1, Y1 = b
        out.append(T((X0 + X1) / 2, (Y0 + Y1) / 2 - 0.5, 'M1  MT3608', 3.2))
        out.append(T((X0 + X1) / 2, (Y0 + Y1) / 2 + 3.5, 'ajustar a 24.0 V ANTES', 2.4, weight='normal', color='#b22'))
        for p in ps:
            X, Y = g2(p['gx'], p['gy']); right = p['pin'].startswith('OUT')
            out.append(T(X + (-2.4 if right else 2.4), Y + 0.9, p['pin'].replace('-', '−'), 2.3,
                         anchor='end' if right else 'start', weight='normal'))
        continue
    if fp in ('HK19F', 'DIP8', 'DIP14', 'DIPSW2'):
        out.append(rect(b, BODYF if fp != 'DIPSW2' else BODY, 0.6))
        X0, Y0, X1, Y1 = b
        p1 = pin(ref, '1'); P1X, P1Y = g2(p1['gx'], p1['gy'])
        out.append(f'<circle cx="{P1X:.2f}" cy="{P1Y:.2f}" r="1.9" fill="none" stroke="#b22" stroke-width="0.45"/>')
        vert = (Y1 - Y0) > (X1 - X0)
        name = {'HK19F': 'K1 HK19F 5V', 'DIPSW2': 'SW1'}.get(fp, ref)
        sub = {'HK19F': 'relevador', 'DIPSW2': '', 'DIP8': val, 'DIP14': val}[fp]
        if fp == 'DIPSW2':
            for pn, t in (('1', '1'), ('2', '2')):
                p = pin(ref, pn); X, Y = g2(p['gx'], p['gy'])
                out.append(T(X, Y - 2.2, t, 2.2, color='#b22'))
            out.append(place(around(b, 'SW1', 2.6), 'SW1', 2.6))
            continue
        rot = -90 if vert else 0
        out.append(T((X0 + X1) / 2 + (1.0 if vert else 0), (Y0 + Y1) / 2 + (0 if vert else -0.3), name, 2.8, rot=rot))
        out.append(T((X0 + X1) / 2 + (3.8 if vert else 0), (Y0 + Y1) / 2 + (0 if vert else 3.0), sub, 2.2, weight='normal', rot=rot))
        continue
    if fp == 'TERM2':
        X0, Y0, X1, Y1 = b
        out.append(rect(b, BODYF, 0.6))
        a, c = TERM[ref]
        p1, p2 = pin(ref, '1'), pin(ref, '2')
        for p, q, t in ((p1, p2, a), (p2, p1, c)):
            X, Y = g2(p['gx'], p['gy']); QX, QY = g2(q['gx'], q['gy'])
            if d['rot'] % 180 == 90:      # bornes en fila horizontal: etiqueta a los lados del cuerpo
                xx = X1 + 1.2 if X > QX else X0 - 1.2
                out.append(T(xx, (Y0 + Y1) / 2 + 0.2, t, 2.6, anchor='start' if X > QX else 'end'))
                LBL.append(text_box(xx, (Y0 + Y1) / 2 + 0.2, t, 2.6, 'start' if X > QX else 'end'))
            else:                          # en columna: etiqueta afuera del borde de la tarjeta
                out.append(T(X1 + 1.2, Y + 1.0, t, 2.6, anchor='start'))
        out.append(T((X0 + X1) / 2, Y0 - 1.0 if d['rot'] % 180 == 90 else Y0 - 1.0, ref, 3.0))
        continue
    if fp == 'TO220V':
        out.append(rect(b, BODYF, 0.3))
        X0, Y0, X1, Y1 = b
        (AX, AY), (BX, BY) = lp(d, -1.0, -1.5), lp(d, 3.0, -1.5)      # aleta metálica (atrás)
        out.append(f'<line x1="{AX:.2f}" y1="{AY:.2f}" x2="{BX:.2f}" y2="{BY:.2f}" stroke="black" stroke-width="1.6"/>')
        MX, MY = lp(d, 1.0, -2.3)
        out.append(T(MX + 0.8, MY + 0.8, 'aleta', 1.9, weight='normal', color='#555', rot=-90 if d['rot'] % 180 == 90 else 0))
        # la aleta metálica (lado del borde "trasero" del cuerpo)
        names = {'B': 'B', 'C': 'C', 'E': 'E'}
        for p in ps:
            X, Y = g2(p['gx'], p['gy'])
            out.append(T(X, Y + (4.2 if d['rot'] in (0, 90) else -2.6) if d['rot'] in (0, 180) else Y + 0.9,
                         names[p['pin']], 2.2, weight='normal', color='#1a5fb4'))
        out.append(place(around(b, 'Q1 TIP31C', 2.6), 'Q1 TIP31C', 2.6))
        continue
    if fp == 'TO92':
        out.append(rect(b, BODY, 0.2))
        (AX, AY), (BX, BY) = lp(d, -0.15, 0.6), lp(d, 2.15, 0.6)      # cara plana
        out.append(f'<line x1="{AX:.2f}" y1="{AY:.2f}" x2="{BX:.2f}" y2="{BY:.2f}" stroke="black" stroke-width="1.3"/>')
        for p, nm in zip(sorted(ps, key=lambda q: q['pin']), TO92PIN[ref]):
            X, Y = g2(p['gx'], p['gy'])
            out.append(T(X, Y + 0.8, nm, 1.7, color='#1a5fb4'))
        out.append(place(around(b, f'{ref} {val}', 2.4), f'{ref} {val}', 2.4))
        continue
    if fp in ('CE100', 'CE200', 'CE100L', 'LED3'):
        X0, Y0, X1, Y1 = b; cx, cy, r = (X0 + X1) / 2, (Y0 + Y1) / 2, (X1 - X0) / 2
        out.append(f'<circle cx="{cx:.2f}" cy="{cy:.2f}" r="{r:.2f}" {BODY}/>')
        LBL.append(b)
        if fp == 'LED3':
            k = pin(ref, 'K'); KX, KY = g2(k['gx'], k['gy'])
            out.append(T(KX + (KX - cx) * 0.9, KY + (KY - cy) * 0.9 + 0.8, 'K', 2.0, color='#1a5fb4'))
            out.append(place(around(b, f'{ref} rojo', 2.4), f'{ref} rojo', 2.4))
            continue
        pp = pin(ref, '+'); PX, PY = g2(pp['gx'], pp['gy'])
        out.append(T(PX + (PX - cx) * 1.1, PY + (PY - cy) * 1.1 + 1.2, '+', 3.4))
        out.append(place(around(b, f'{ref} {val}', 2.3), f'{ref} {val}', 2.3))
        continue
    if fp == 'HDR2':
        out.append(rect(b, BODY, 0.3))
        out.append(place(around(b, f'{ref} {HDR[ref]}', 2.4), f'{ref} {HDR[ref]}', 2.4))
        continue
    if fp == 'CFILM':
        X0, Y0, X1, Y1 = b
        out.append(rect(b, BODYF, 0.8))
        out.append(T((X0 + X1) / 2, (Y0 + Y1) / 2 - 0.2, ref, 3.0))
        out.append(T((X0 + X1) / 2, (Y0 + Y1) / 2 + 3.0, '2.2µF ≥100V (10 o 15 mm)', 1.9, weight='normal'))
        continue
    if fp == 'R100':
        if ref == 'W1':
            a, c = ps
            (AX, AY), (BX, BY) = g2(a['gx'], a['gy']), g2(c['gx'], c['gy'])
            out.append(f'<line x1="{AX:.2f}" y1="{AY:.2f}" x2="{BX:.2f}" y2="{BY:.2f}" stroke="#c00" stroke-width="0.8"/>')
            out.append(place(around((min(AX, BX), min(AY, BY), max(AX, BX), max(AY, BY)), 'W1 alambre', 2.3), 'W1 alambre', 2.3, color='#c00'))
        else:
            p1 = pin(ref, '1'); X, Y = g2(p1['gx'], p1['gy'])
            out.append(f'<circle cx="{X:.2f}" cy="{Y:.2f}" r="1.9" {BODY}/>')
            out.append(place(around((X - 1.9, Y - 1.9, X + 1.9, Y + 1.9), f'{ref} {val} (parada)', 2.3), f'{ref} {val} (parada)', 2.3))
        continue
    if fp == 'TP':
        p = ps[0]; X, Y = g2(p['gx'], p['gy'])
        txt = f'{ref} {val}'
        out.append(place([(X + 2.4, Y - 1.4, 'start'), (X + 2.4, Y + 3.0, 'start'), (X - 2.4, Y - 1.4, 'end'), (X - 2.4, Y + 3.0, 'end')],
                         txt, 2.2, color='#1a5fb4'))
        continue
    # axiales y cerámicos: R400, R500, D300, D400, C200
    if b is None: continue
    X0, Y0, X1, Y1 = b
    if fp == 'C200':
        out.append(rect(b, BODY, min(X1 - X0, Y1 - Y0) / 2))
    else:
        out.append(rect(b, BODYF, 0.4 if fp in ('D300', 'D400') else min(X1 - X0, Y1 - Y0) / 2))
    LBL.append(b)
    if fp in ('D300', 'D400'):
        k = pin(ref, 'K'); KX, KY = g2(k['gx'], k['gy'])
        if horiz:
            bx = X1 - 1.0 if KX > CX else X0 + 0.2
            out.append(f'<rect x="{bx:.2f}" y="{Y0:.2f}" width="0.8" height="{Y1-Y0:.2f}" fill="black"/>')
        else:
            by = Y1 - 1.0 if KY > CY else Y0 + 0.2
            out.append(f'<rect x="{X0:.2f}" y="{by:.2f}" width="{X1-X0:.2f}" height="0.8" fill="black"/>')
    txt = f'{ref} {val}'.replace(' 1/2W', ' ½W')
    out.append(place(around(b, txt, 2.2), txt, 2.2))

if TXT:
    X, Y = g2(0, 0)
    out.append(T(ox2 + (TXT['x'] + TXT['w'] / 2) * S, oy2 + (TXT['y'] + TXT['h'] * 0.75) * S,
                 'texto "HART DIY v2.0" en el cobre', 2.2, weight='normal', color='#777'))
# puentes de alambre
for j in D['jumpers']:
    (AX, AY), (BX, BY) = g2(*j['a']), g2(*j['b'])
    out.append(f'<line x1="{AX:.2f}" y1="{AY:.2f}" x2="{BX:.2f}" y2="{BY:.2f}" stroke="#d00" stroke-width="0.9" stroke-linecap="round"/>')
    for (X, Y) in ((AX, AY), (BX, BY)):
        out.append(f'<circle cx="{X:.2f}" cy="{Y:.2f}" r="1.0" fill="#d00"/>')
    mx, my = (AX + BX) / 2, (AY + BY) / 2
    out.append(place([(mx, my - 1.2, 'middle'), (mx, my + 3.0, 'middle'), (mx + 2, my + 1, 'start'), (mx - 2, my + 1, 'end')],
                     j['name'], 2.4, color='#d00'))
for (hx, hy, hd) in D['holes']:
    out.append(f'<circle cx="{ox2+hx*S:.2f}" cy="{oy2+hy*S:.2f}" r="{hd/2*S:.2f}" fill="white" stroke="black" stroke-width="0.4"/>')
notes = ['SW1: interruptor 1 = ESCRITURA HART, 2 = ARMAR 24V (ambos en OFF por defecto). Cara plana de Q2/Q3 y aleta de Q1 como se dibujan.',
         'Orden: puentes A1…A' + str(NJ) + ' y W1 → resistencias y diodos (banda = cátodo) → bases DIP y SW1 → cerámicos → transistores → K1 → '
         'electrolíticos (+) → C1/C2 → borneras, tiras y LED → MT3608 (ya ajustado a 24.0 V).',
         'Q2 BC547: C-B-E; Q3 2N2222A: E-B-C (letras azules en cada pata). Q1 TIP31C parado, B-C-E, sin disipador. '
         'Círculo rojo = pin 1. U1 MCP6002, U2 74HC4066: en base DIP.',
         'Tira derecha del ESP32: suelda la fila que coincida con tu DevKit (0.9" o 1.0"). '
         'El USB queda en el borde para el power bank. ADS1115 en tira hembra de 10 pines.',
         'JP1 BOOST puesto = usa el elevador interno; JP2 solo para transmisor de 4 hilos. '
         'Usa alambre forrado (de cable UTP) en los puentes largos o que pasan bajo el ESP32 y el ADS1115.']
yy = oy2 + H * S + 5.5
for n in notes:
    for ln in wrap(n, 178):
        out.append(T(10, yy, ln, 2.3, anchor='start', weight='normal')); yy += 3.4
assert yy < PH2 + 1, 'las notas del montaje no caben'
out.append('</svg>')
open('../pcb_montaje.svg', 'w').write('\n'.join(out))
cairosvg.svg2pdf(url='../pcb_montaje.svg', write_to='../pcb_montaje.pdf')
cairosvg.svg2png(url='../pcb_montaje.svg', write_to='../pcb_montaje.png', output_width=2600, background_color='white')
print('ok', NJ, 'puentes')

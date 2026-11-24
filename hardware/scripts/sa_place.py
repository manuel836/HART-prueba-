"""
sa_place.py — Colocación automática por recocido simulado para PCB de UNA cara.
Costo = longitud de árbol mínimo por red + penalización por CRUCES entre redes
(un cruce en una cara = un puente de alambre) + traslapes de pads/cuerpos + bordes.
Las partes en FIXED no se mueven. Escribe el resultado en place_sa.json.
  python sa_place.py [semilla] [iteraciones]
"""
import sys, math, random, json
import numpy as np
from pcb_lib import FOOTPRINTS, rot_xy, G, LOW_PROFILE
from netlist import PARTS

W, H = 58, 46
HOLES_G = [(4.0 / G, 4.0 / G), (W - 4.0 / G, 4.0 / G), (4.0 / G, H - 4.0 / G), (W - 4.0 / G, H - 4.0 / G)]
FIXED = {'U3': (24, 29, 0), 'J1': (30, 2, 90), 'K1': (45, 6, 90), 'U4': (36, 15, 0), 'M1': (40, 38, 0), 'J3': (56, 30, 180)}
EDGE_OK = {'TERM2'}                      # puede sobresalir del borde (bornera)
NET_W = {'GND': 0.15}                    # GND se rutea al final y con más libertad
LAMBDA_X = 9.0                           # costo de un cruce (en unidades de rejilla)
SPACING_PEN = 4.0                        # pads de partes distintas pegados (sin canal entre ellos)
INTERIOR = (24.5, 28.5, 32.5, 43.5)      # entre las tiras del ESP32: reservar para pistas
INTERIOR_PEN = 6.0

refs = [p[0] for p in PARTS]
fp_of = {p[0]: p[2] for p in PARTS}
pins_of = {p[0]: p[3] for p in PARTS}

def pad_r(shape):
    s = shape
    if s[0] == 'round': return s[1] / 2
    if s[0] == 'square': return s[1] / 2 * 1.15
    return max(s[1], s[2]) / 2

# geometría relativa por rotación
GEO = {}
for ref in refs:
    f = FOOTPRINTS[fp_of[ref]]
    GEO[ref] = {}
    for rot in (0, 90, 180, 270):
        pads = []
        for (pin, dx, dy, sh) in f['pads']:
            rx, ry = rot_xy(dx, dy, rot)
            pads.append((rx, ry, pins_of[ref].get(pin), pad_r(sh)))
        body = None
        if f['body']:
            b = f['body']
            if b[0] == 'circle': x0, y0, x1, y1 = b[1] - b[3], b[2] - b[3], b[1] + b[3], b[2] + b[3]
            else: x0, y0, x1, y1 = b[1], b[2], b[3], b[4]
            pts = [rot_xy(x, y, rot) for x, y in ((x0, y0), (x1, y1))]
            xs = sorted(p[0] for p in pts); ys = sorted(p[1] for p in pts)
            body = (xs[0], ys[0], xs[1], ys[1])
        GEO[ref][rot] = (pads, body)

NETS = sorted({n for r in refs for n in pins_of[r].values() if n})
NET_REFS = {n: [r for r in refs if n in pins_of[r].values()] for n in NETS}

class State:
    def __init__(self, pos):
        self.pos = dict(pos)
    def pads(self, ref):
        x, y, r = self.pos[ref]
        return [(x + dx, y + dy, n, rr) for (dx, dy, n, rr) in GEO[ref][r][0]]
    def body(self, ref):
        x, y, r = self.pos[ref]
        b = GEO[ref][r][1]
        return None if b is None else (x + b[0], y + b[1], x + b[2], y + b[3])

def mst(points):
    n = len(points)
    if n < 2: return []
    P = np.array(points, float)
    inT = np.zeros(n, bool); inT[0] = True
    d = np.hypot(P[:, 0] - P[0, 0], P[:, 1] - P[0, 1]); par = np.zeros(n, int)
    edges = []
    for _ in range(n - 1):
        d2 = np.where(inT, np.inf, d); j = int(np.argmin(d2))
        edges.append((tuple(P[par[j]]), tuple(P[j])))
        inT[j] = True
        nd = np.hypot(P[:, 0] - P[j, 0], P[:, 1] - P[j, 1])
        upd = nd < d; par[upd] = j; d = np.minimum(d, nd)
    return edges

def crosses(A, B):
    """Número de cruces propios entre segmentos A (n,4) y B (m,4)."""
    if len(A) == 0 or len(B) == 0: return 0
    A = A[:, None, :]; B = B[None, :, :]
    def orient(px, py, qx, qy, rx, ry): return (qx - px) * (ry - py) - (qy - py) * (rx - px)
    o1 = orient(A[..., 0], A[..., 1], A[..., 2], A[..., 3], B[..., 0], B[..., 1])
    o2 = orient(A[..., 0], A[..., 1], A[..., 2], A[..., 3], B[..., 2], B[..., 3])
    o3 = orient(B[..., 0], B[..., 1], B[..., 2], B[..., 3], A[..., 0], A[..., 1])
    o4 = orient(B[..., 0], B[..., 1], B[..., 2], B[..., 3], A[..., 2], A[..., 3])
    return int(np.count_nonzero((o1 * o2 < -1e-9) & (o3 * o4 < -1e-9)))

NET_ID = {n: i for i, n in enumerate(NETS)}
GND_ID = NET_ID.get('GND', -1)

def cross_mat(A, B):
    if len(A) == 0 or len(B) == 0: return np.zeros((len(A), len(B)), bool)
    a = A[:, None, :]; b = B[None, :, :]
    def orient(px, py, qx, qy, rx, ry): return (qx - px) * (ry - py) - (qy - py) * (rx - px)
    o1 = orient(a[..., 0], a[..., 1], a[..., 2], a[..., 3], b[..., 0], b[..., 1])
    o2 = orient(a[..., 0], a[..., 1], a[..., 2], a[..., 3], b[..., 2], b[..., 3])
    o3 = orient(b[..., 0], b[..., 1], b[..., 2], b[..., 3], a[..., 0], a[..., 1])
    o4 = orient(b[..., 0], b[..., 1], b[..., 2], b[..., 3], a[..., 2], a[..., 3])
    return (o1 * o2 < -1e-9) & (o3 * o4 < -1e-9)

def wcross(A, la, B, lb):
    M = cross_mat(A, B)
    if M.size == 0: return 0.0
    diff = la[:, None] != lb[None, :]
    w = np.where((la[:, None] == GND_ID) | (lb[None, :] == GND_ID), 0.35, 1.0)
    return float((M & diff).astype(float).__mul__(w).sum())

class Cost:
    def __init__(self, st):
        self.st = st
        self.recompute_all()
    def net_points(self, net):
        pts = []
        for ref in NET_REFS[net]:
            for (x, y, n, r) in self.st.pads(ref):
                if n == net: pts.append((x, y))
        return pts
    def edges_of(self, net):
        return np.array([a + b for a, b in mst(self.net_points(net))], float).reshape(-1, 4)
    def recompute_all(self):
        self.edges = {n: self.edges_of(n) for n in NETS}
        self.wl = {n: float(np.hypot(e[:, 2] - e[:, 0], e[:, 3] - e[:, 1]).sum()) * NET_W.get(n, 1.0) for n, e in self.edges.items()}
    def glob(self, exclude):
        arrs = [self.edges[n] for n in NETS if n not in exclude and len(self.edges[n])]
        labs = [np.full(len(self.edges[n]), NET_ID[n]) for n in NETS if n not in exclude and len(self.edges[n])]
        if not arrs: return np.zeros((0, 4)), np.zeros(0, int)
        return np.concatenate(arrs), np.concatenate(labs)
    def total_cross(self):
        E, L = self.glob(set())
        return wcross(E, L, E, L) / 2
    def cross_of(self, nets, edges):
        B, lb = self.glob(set(nets))
        A = [edges[n] for n in nets if len(edges[n])]
        if not A: return 0.0
        la = np.concatenate([np.full(len(edges[n]), NET_ID[n]) for n in nets if len(edges[n])])
        A = np.concatenate(A)
        return wcross(A, la, B, lb) + wcross(A, la, A, la) / 2

def overlap_pen(st, ref):
    """Penalización de la parte 'ref' contra todas las demás + bordes + barrenos."""
    pen = 0.0
    pads = st.pads(ref); body = st.body(ref)
    fp = fp_of[ref]
    for (x, y, n, r) in pads:
        if x < 1 or y < 1 or x > W - 1 or y > H - 1: pen += 500
        for (hx, hy) in HOLES_G:
            d = math.hypot(x - hx, y - hy) * G
            if d < 4.6: pen += 30 * (4.6 - d)
    if not FOOTPRINTS[fp].get('elevated'):
        for (x, y, n, r) in pads:
            if INTERIOR[0] < x < INTERIOR[2] and INTERIOR[1] < y < INTERIOR[3]: pen += INTERIOR_PEN
    if body:
        x0, y0, x1, y1 = body
        m = 0.6 if fp in EDGE_OK else 0.0
        if x0 < -m or y0 < -m or x1 > W + m or y1 > H + m: pen += 400
    for other in refs:
        if other == ref: continue
        for (x, y, n, r) in pads:
            for (ox, oy, on, orr) in st.pads(other):
                if abs(x - ox) > 2 or abs(y - oy) > 2: continue
                need = (r + orr + 0.55) / G
                d = math.hypot(x - ox, y - oy)
                if d < need and not (n and n == on and d > 0.5): pen += 60 * (need - d + 0.1)
                elif d < 1.9 and not (n and n == on): pen += SPACING_PEN     # deja canal para pistas
        ob = st.body(other)
        if body and ob:
            fa, fb = FOOTPRINTS[fp], FOOTPRINTS[fp_of[other]]
            if (fa.get('elevated') and fp_of[other] in LOW_PROFILE) or (fb.get('elevated') and fp in LOW_PROFILE):
                pass
            else:
                ix = min(body[2], ob[2]) - max(body[0], ob[0]); iy = min(body[3], ob[3]) - max(body[1], ob[1])
                if ix > 0.05 and iy > 0.05: pen += 40 * (ix * iy + 0.5)
        # pads ajenos debajo de un cuerpo que va pegado a la tarjeta
        if body and not FOOTPRINTS[fp].get('elevated'):
            for (ox, oy, on, orr) in st.pads(other):
                if body[0] + 0.25 < ox < body[2] - 0.25 and body[1] + 0.25 < oy < body[3] - 0.25: pen += 100
        if ob and not FOOTPRINTS[fp_of[other]].get('elevated'):
            for (x, y, n, r) in pads:
                if ob[0] + 0.25 < x < ob[2] - 0.25 and ob[1] + 0.25 < y < ob[3] - 0.25: pen += 100
    return pen

def total_overlap(st):
    return sum(overlap_pen(st, r) for r in refs) / 2

def anneal(seed, iters, init=None, T0=30.0):
    rng = random.Random(seed)
    pos = {}
    for ref in refs:
        if ref in FIXED: pos[ref] = FIXED[ref]
        elif init and ref in init: pos[ref] = tuple(init[ref])
        else: pos[ref] = (rng.randint(3, W - 3), rng.randint(3, H - 3), rng.choice((0, 90, 180, 270)))
    st = State(pos); C = Cost(st)
    wl = sum(C.wl.values()); cx = C.total_cross(); ov = total_overlap(st)
    cost = wl + LAMBDA_X * cx + ov
    movable = [r for r in refs if r not in FIXED]
    T1 = 0.05
    best = (cost, dict(st.pos))
    for it in range(iters):
        T = T0 * (T1 / T0) ** (it / iters)
        ref = rng.choice(movable)
        old = st.pos[ref]
        mv = rng.random()
        span = max(1, int(round(6 * (T / T0) ** 0.5)) + 1)
        if mv < 0.15: new = (old[0], old[1], rng.choice((0, 90, 180, 270)))
        elif mv < 0.25:
            other = rng.choice(movable)
            if other == ref: continue
            o2 = st.pos[other]
            nets_aff = {n for (_, _, n, _) in st.pads(ref) + st.pads(other) if n}
            before_ov = overlap_pen(st, ref) + overlap_pen(st, other)
            old_edges = {n: C.edges[n] for n in nets_aff}
            before_x = C.cross_of(nets_aff, old_edges)
            before_wl = sum(C.wl[n] for n in nets_aff)
            st.pos[ref] = (o2[0], o2[1], old[2]); st.pos[other] = (old[0], old[1], o2[2])
            new_edges = {n: C.edges_of(n) for n in nets_aff}
            new_wl = {n: float(np.hypot(e[:, 2] - e[:, 0], e[:, 3] - e[:, 1]).sum()) * NET_W.get(n, 1.0) for n, e in new_edges.items()}
            after_x = C.cross_of(nets_aff, new_edges)
            after_ov = overlap_pen(st, ref) + overlap_pen(st, other)
            d = (sum(new_wl.values()) - before_wl) + LAMBDA_X * (after_x - before_x) + (after_ov - before_ov)
            if d < 0 or rng.random() < math.exp(-d / T):
                C.edges.update(new_edges); C.wl.update(new_wl); cost += d
            else:
                st.pos[ref] = old; st.pos[other] = o2
            continue
        else: new = (old[0] + rng.randint(-span, span), old[1] + rng.randint(-span, span), old[2])
        nets_aff = {n for (_, _, n, _) in st.pads(ref) if n}
        before_ov = overlap_pen(st, ref)
        before_x = C.cross_of(nets_aff, {n: C.edges[n] for n in nets_aff})
        before_wl = sum(C.wl[n] for n in nets_aff)
        st.pos[ref] = new
        new_edges = {n: C.edges_of(n) for n in nets_aff}
        new_wl = {n: float(np.hypot(e[:, 2] - e[:, 0], e[:, 3] - e[:, 1]).sum()) * NET_W.get(n, 1.0) for n, e in new_edges.items()}
        after_x = C.cross_of(nets_aff, new_edges)
        after_ov = overlap_pen(st, ref)
        d = (sum(new_wl.values()) - before_wl) + LAMBDA_X * (after_x - before_x) + (after_ov - before_ov)
        if d < 0 or rng.random() < math.exp(-d / T):
            C.edges.update(new_edges); C.wl.update(new_wl); cost += d
            if cost < best[0]: best = (cost, dict(st.pos))
        else:
            st.pos[ref] = old
        if it % 20000 == 0:
            print(f'  it {it:6d} T={T:6.2f} costo={cost:8.1f}', flush=True)
    st = State(best[1]); C = Cost(st)
    return best[1], sum(C.wl.values()), C.total_cross(), total_overlap(st)

if __name__ == '__main__':
    seed = int(sys.argv[1]) if len(sys.argv) > 1 else 1
    iters = int(sys.argv[2]) if len(sys.argv) > 2 else 120000
    init = None; T0 = 30.0
    if len(sys.argv) > 3:
        import gen_pcb
        init = {k: list(v) for k, v in gen_pcb.PLACE.items()} if sys.argv[3] == 'PLACE' else json.load(open(sys.argv[3]))
        T0 = float(sys.argv[4]) if len(sys.argv) > 4 else 4.0
    pos, wl, cx, ov = anneal(seed, iters, init, T0)
    print(f'semilla {seed}: largo={wl:.0f} cruces={cx:.1f} traslapes={ov:.1f}')
    json.dump({k: list(v) for k, v in pos.items()}, open(f'/tmp/place_sa_{seed}.json', 'w'))

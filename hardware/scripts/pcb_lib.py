"""
pcb_lib.py — Mini-EDA para una PCB de una cara (baquelita, planchado de tóner):
huellas THT en rejilla de 0.1", ruteador en rejilla (Dijkstra multi-terminal),
DRC geométrico (separación real entre cobres) y verificación de conectividad
contra el netlist. Todas las medidas en mm salvo la rejilla (1 = 2.54 mm).
"""
import math, heapq, itertools
from collections import defaultdict

G = 2.54
CLR = 0.5            # separación mínima entre cobres de redes distintas (mm)

# ------------------------------------------------------------------ huellas
# pad: (nombre, dx, dy, forma) ; forma: ('round', d) | ('oval', w, h) | ('square', s)
RND = ('round', 1.9)
FOOTPRINTS = {
    'R400':  {'pads': [('1', 0, 0, RND), ('2', 4, 0, RND)], 'drill': 0.8, 'body': ('rect', 0.7, -0.45, 3.3, 0.45)},
    'R100':  {'pads': [('1', 0, 0, ('round', 1.7)), ('2', 1, 0, ('round', 1.7))], 'drill': 0.8, 'body': ('circle', 0.0, 0, 0.55)},
    'D300':  {'pads': [('A', 0, 0, RND), ('K', 3, 0, ('square', 1.7))], 'drill': 0.8, 'body': ('diode', 0.6, -0.4, 2.4, 0.4)},
    'C200':  {'pads': [('1', 0, 0, RND), ('2', 2, 0, RND)], 'drill': 0.8, 'body': ('rect', 0.0, -0.45, 2.0, 0.45)},
    'CE100': {'pads': [('+', 0, 0, ('square', 1.6)), ('-', 1, 0, ('round', 1.7))], 'drill': 0.8, 'body': ('circle', 0.5, 0, 1.05)},
    'CE200': {'pads': [('+', 0, 0, ('square', 1.7)), ('-', 2, 0, RND)], 'drill': 0.8, 'body': ('circle', 1.0, 0, 1.25)},
    'CFILM': {'pads': [('1', 0, 0, RND), ('2', 4, 0, RND), ('2', 6, 0, RND)], 'drill': 0.9, 'body': ('rect', -0.6, -1.6, 6.6, 1.6)},
    'DIP8':  {'pads': [(str(i + 1), 0, i, ('oval', 2.0, 1.6)) for i in range(4)] +
                      [(str(8 - i), 3, i, ('oval', 2.0, 1.6)) for i in range(4)], 'drill': 0.8,
              'body': ('dip', -0.2, -0.6, 3.2, 3.6)},
    'DIP14': {'pads': [(str(i + 1), 0, i, ('oval', 2.0, 1.6)) for i in range(7)] +
                      [(str(14 - i), 3, i, ('oval', 2.0, 1.6)) for i in range(7)], 'drill': 0.8,
              'body': ('dip', -0.2, -0.6, 3.2, 6.6)},
    'HDR5':  {'pads': [('1', 0, 0, ('square', 1.6))] + [(str(i + 1), 0, i, ('round', 1.8)) for i in range(1, 5)], 'drill': 1.0,
              'body': ('rect', -0.5, -0.5, 0.5, 4.5)},
    'TERM2': {'pads': [('1', 0, 0, ('round', 3.0)), ('2', 0, 2, ('round', 3.0))], 'drill': 1.3,
              'body': ('rect', -2.2, -1.0, 1.0, 3.0)},
    'TP':    {'pads': [('1', 0, 0, ('round', 2.2))], 'drill': 1.0, 'body': None},
    'JMP':   {'pads': [], 'drill': 0.8, 'body': None},
    # ---------------------------------------------------------------- v2
    # ESP32 DevKit V1 30 pines: columna izquierda L1(EN)..L15(VIN); derecha R1(D23)..R15(3V3)
    # en x=9 (modelos de 0.9") y R1b..R15b en x=10 (modelos de 1.0"). Va elevado en tiras hembra.
    'ESP32DK': {'pads': [('L1', 0, 0, ('square', 1.7))] + [(f'L{i+1}', 0, i, ('round', 1.8)) for i in range(1, 15)] +
                        [(f'R{i+1}', 9, i, ('round', 1.8)) for i in range(15)] +
                        [(f'R{i+1}b', 10, i, ('round', 1.8)) for i in range(15)],
                'drill': 1.0, 'body': ('rect', -0.7, -3.0, 10.7, 17.3), 'elevated': True},
    'HDR2':  {'pads': [('1', 0, 0, ('square', 1.7)), ('2', 1, 0, ('round', 1.8))], 'drill': 1.0,
              'body': ('rect', -0.5, -0.5, 1.5, 0.5)},
    'MT3608': {'pads': [('IN+', 0, 0, ('round', 2.4)), ('IN-', 0, 5, ('round', 2.4)),
                        ('OUT+', 13, 0, ('round', 2.4)), ('OUT-', 13, 5, ('round', 2.4))], 'drill': 1.1,
               'body': ('rect', -0.9, -1.2, 13.9, 6.2)},
    'D400':  {'pads': [('A', 0, 0, ('round', 2.0)), ('K', 4, 0, ('square', 1.8))], 'drill': 1.0,
              'body': ('diode', 0.9, -0.55, 3.1, 0.55)},
    'CE100L': {'pads': [('+', 0, 0, ('square', 1.6)), ('-', 1, 0, ('round', 1.7))], 'drill': 0.8,
               'body': ('circle', 0.5, 0, 1.3)},
    'TO220V': {'pads': [('B', 0, 0, ('oval', 1.7, 2.4)), ('C', 1, 0, ('oval', 1.7, 2.4)), ('E', 2, 0, ('oval', 1.7, 2.4))],
               'drill': 1.1, 'body': ('rect', -1.0, -1.5, 3.0, 0.5)},
    'TO92':  {'pads': [('1', 0, 0, ('oval', 1.5, 2.0)), ('2', 1, 0, ('oval', 1.5, 2.0)), ('3', 2, 0, ('oval', 1.5, 2.0))],
              'drill': 0.8, 'body': ('rect', 0.0, -0.95, 2.0, 0.6)},
    'HK19F': {'pads': [('1', 0, 0, ('oval', 2.0, 1.6)), ('4', 0, 3, ('oval', 2.0, 1.6)), ('6', 0, 5, ('oval', 2.0, 1.6)),
                       ('8', 0, 7, ('oval', 2.0, 1.6)), ('16', 3, 0, ('oval', 2.0, 1.6)), ('13', 3, 3, ('oval', 2.0, 1.6)),
                       ('11', 3, 5, ('oval', 2.0, 1.6)), ('9', 3, 7, ('oval', 2.0, 1.6))], 'drill': 0.9,
              'body': ('rect', -0.5, -0.8, 3.5, 7.8)},
    'DIPSW2': {'pads': [('1', 0, 0, ('oval', 2.0, 1.6)), ('2', 0, 1, ('oval', 2.0, 1.6)),
                        ('3', 3, 1, ('oval', 2.0, 1.6)), ('4', 3, 0, ('oval', 2.0, 1.6))], 'drill': 0.8,
               'body': ('rect', -0.5, -0.7, 3.5, 1.7)},
    'LED3':  {'pads': [('A', 0, 0, ('round', 1.7)), ('K', 1, 0, ('square', 1.6))], 'drill': 0.8,
              'body': ('circle', 0.5, 0, 0.8)},
    'R500':  {'pads': [('1', 0, 0, RND), ('2', 5, 0, RND)], 'drill': 0.9, 'body': ('rect', 0.9, -0.6, 4.1, 0.6)},
    'ADS1115M': {'pads': [('1', 0, 0, ('square', 1.7))] + [(str(i + 1), i, 0, ('round', 1.8)) for i in range(1, 10)],
                 'drill': 1.0, 'body': ('rect', -1.0, -0.6, 10.0, 6.3)},
}
# Huellas bajas que pueden quedar debajo de un módulo elevado (ESP32 en tiras hembra)
LOW_PROFILE = {'R400', 'R100', 'C200', 'D300', 'TP'}

def rot_xy(dx, dy, rot):
    rot %= 360
    if rot == 0: return dx, dy
    if rot == 90: return -dy, dx
    if rot == 180: return -dx, -dy
    if rot == 270: return dy, -dx
    raise ValueError(rot)

class Pad:
    def __init__(self, ref, pin, net, gx, gy, shape, drill, rot):
        self.ref, self.pin, self.net, self.gx, self.gy, self.drill = ref, pin, net, gx, gy, drill
        s = shape
        if s[0] == 'oval' and rot % 180 == 90:
            s = ('oval', s[2], s[1])
        self.shape = s
    @property
    def xy(self): return (self.gx * G, self.gy * G)
    def capsule(self):
        """(p1, p2, r) en mm. Óvalos -> cápsula; cuadrados -> círculo conservador."""
        x, y = self.xy
        s = self.shape
        if s[0] == 'round': return ((x, y), (x, y), s[1] / 2)
        if s[0] == 'square': return ((x, y), (x, y), s[1] / 2 * 1.15)
        w, h = s[1], s[2]
        if w >= h:
            r = h / 2; d = (w - h) / 2; return ((x - d, y), (x + d, y), r)
        r = w / 2; d = (h - w) / 2; return ((x, y - d), (x, y + d), r)

class Board:
    def __init__(self, W, H, holes=()):
        self.W, self.H = W, H
        self.parts = {}          # ref -> dict
        self.pads = []
        self.tracks = []         # (net, (x1,y1), (x2,y2), width) en rejilla
        self.jumpers = []        # (net, (x1,y1), (x2,y2)) en rejilla
        self.holes = list(holes) # (x_mm, y_mm, d_mm)
        self.keepout = set()     # celdas prohibidas para pistas
        self.texts = []
        self.widths = {}

    def place(self, ref, fp, gx, gy, rot, pinmap, value=''):
        f = FOOTPRINTS[fp]
        self.parts[ref] = dict(fp=fp, gx=gx, gy=gy, rot=rot, value=value)
        for (pin, dx, dy, shape) in f['pads']:
            rx, ry = rot_xy(dx, dy, rot)
            net = pinmap.get(pin)
            self.pads.append(Pad(ref, pin, net, gx + rx, gy + ry, shape, f['drill'], rot))

    def add_jumper(self, net, a, b):
        self.jumpers.append((net, a, b))
        for c in (a, b):
            self.pads.append(Pad('JP', '', net, c[0], c[1], ('round', 2.0), 0.8, 0))

    # ------------------------------------------------------------- ruteo
    def width_of(self, net):
        return self.widths.get(net, 0.9)

    def _pad_clear(self, pad, px, py, w):
        (a, b, r) = pad.capsule()
        return seg_point_dist(a, b, (px, py)) - r - w / 2

    def build_grid(self):
        self.pad_at = {}
        for p in self.pads:
            self.pad_at[(p.gx, p.gy)] = p
        self.owner = {}
        for p in self.pads:
            self.owner[(p.gx, p.gy)] = p.net if p.net else '__NC__'
        for (net, a, b, w) in self.tracks:
            for c in cells_on_segment(a, b):
                self.owner[c] = net
        # celdas bloqueadas por cercanía a pads de otra red (por ancho de pista)
        self.near = defaultdict(list)   # celda -> lista de pads cercanos
        for p in self.pads:
            for dx in range(-2, 3):
                for dy in range(-2, 3):
                    self.near[(p.gx + dx, p.gy + dy)].append(p)
        for (hx, hy, hd) in self.holes:
            for x in range(self.W + 1):
                for y in range(self.H + 1):
                    if math.hypot(x * G - hx, y * G - hy) < hd / 2 + 2.0:
                        self.keepout.add((x, y))

    def cell_ok(self, c, net, w):
        x, y = c
        if x < 1 or y < 1 or x > self.W - 1 or y > self.H - 1: return False
        if c in self.keepout: return False
        o = self.owner.get(c)
        if o is not None and o != net: return False
        for p in self.near.get(c, ()):
            if p.net != net and self._pad_clear(p, x * G, y * G, w) < CLR: return False
        return True

    def diag_ok(self, a, b, net, w):
        # las dos celdas laterales no deben ser de otra red
        s1 = (a[0], b[1]); s2 = (b[0], a[1])
        for s in (s1, s2):
            o = self.owner.get(s)
            if o is not None and o != net: return False
        mx, my = (a[0] + b[0]) / 2 * G, (a[1] + b[1]) / 2 * G
        for p in self.near.get(a, []) + self.near.get(b, []):
            if p.net != net:
                (pa, pb, r) = p.capsule()
                d = seg_seg_dist(pa, pb, (a[0] * G, a[1] * G), (b[0] * G, b[1] * G))
                if d - r - w / 2 < CLR: return False
        return True

    def via_ok(self, c, net):
        """¿Se puede poner un barreno de puente en la celda c para 'net'?"""
        if not self.cell_ok(c, net, 1.9): return False
        if c in self.pad_at and self.pad_at[c].net != net: return False
        # una pista diagonal ajena que pasa entre dos vecinos ortogonales queda muy cerca
        x, y = c
        for (a, b) in (((x + 1, y), (x, y + 1)), ((x + 1, y), (x, y - 1)), ((x - 1, y), (x, y + 1)), ((x - 1, y), (x, y - 1))):
            oa, ob = self.owner.get(a), self.owner.get(b)
            if oa is not None and oa == ob and oa != net and oa != '__NC__': return False
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                o = self.owner.get((c[0] + dx, c[1] + dy))
                if (dx or dy) and o is not None and o != net and (c[0] + dx, c[1] + dy) in self.pad_at: return False
        return True

    def add_via(self, c, net):
        if c in self.pad_at: return
        p = Pad('JP', '', net, c[0], c[1], ('round', 1.9), 0.8, 0)
        self.pads.append(p); self.pad_at[c] = p; self.owner[c] = net
        for dx in range(-2, 3):
            for dy in range(-2, 3):
                self.near[(c[0] + dx, c[1] + dy)].append(p)

    def route_net(self, net, allow_diag=True, extra_cost=None, allow_jumpers=False):
        w = self.width_of(net)
        pads = [p for p in self.pads if p.net == net]
        if len(pads) < 2: return True
        tree = set()
        for (n, a, b, _) in self.tracks:
            if n == net: tree |= set(cells_on_segment(a, b))
        targets = {(p.gx, p.gy) for p in pads}
        # componentes ya conectadas: arrancar desde el primer pad
        tree.add((pads[0].gx, pads[0].gy))
        tree = self._grow(tree, net)
        remaining = targets - tree
        while remaining:
            path = self._dijkstra(tree, remaining, net, w, allow_diag, extra_cost, allow_jumpers)
            if path is None:
                return False
            self.commit_path(net, path, w)
            tree |= set(path)
            tree = self._grow(tree, net)
            remaining = targets - tree
        return True

    def commit_path(self, net, path, w):
        for c1, c2 in zip(path, path[1:]):
            if max(abs(c1[0] - c2[0]), abs(c1[1] - c2[1])) > 1:
                self.add_via(c1, net); self.add_via(c2, net)
                self.jumpers.append((net, c1, c2))
            else:
                self.tracks.append((net, c1, c2, w))
            self.owner[c1] = net; self.owner[c2] = net

    def _grow(self, tree, net):
        # añade celdas de la misma red conectadas por pistas existentes
        adj = defaultdict(set)
        for (n, a, b, _) in self.tracks:
            if n == net:
                adj[a].add(b); adj[b].add(a)
        for (n, a, b) in self.jumpers:
            if n == net:
                adj[a].add(b); adj[b].add(a)
        stack = list(tree); seen = set(tree)
        while stack:
            c = stack.pop()
            for d in adj[c]:
                if d not in seen:
                    seen.add(d); stack.append(d)
        return seen

    def _dijkstra(self, sources, targets, net, w, allow_diag, extra_cost, allow_jumpers=False):
        DIRS = [(1, 0), (-1, 0), (0, 1), (0, -1)]
        if allow_diag: DIRS += [(1, 1), (1, -1), (-1, 1), (-1, -1)]
        dist = {}; prev = {}; pq = []
        for s in sources:
            dist[(s, None)] = 0.0
            heapq.heappush(pq, (0.0, s, None))
        while pq:
            d, c, dirn = heapq.heappop(pq)
            if dist.get((c, dirn), 1e18) < d: continue
            if c in targets:
                path = [c]; key = (c, dirn)
                while key in prev:
                    key = prev[key]; path.append(key[0])
                return path[::-1]
            for (dx, dy) in DIRS:
                n = (c[0] + dx, c[1] + dy)
                if not self.cell_ok(n, net, w): continue
                # no atravesar pads de la misma red que no son destino? (permitido)
                diag = dx != 0 and dy != 0
                if diag and not self.diag_ok(c, n, net, w): continue
                step = 1.45 if diag else 1.0
                if dirn is not None and dirn != (dx, dy): step += 0.35
                # preferir no pegarse a pads ajenos
                for p in self.near.get(n, ()):
                    if p.net != net and abs(p.gx - n[0]) + abs(p.gy - n[1]) == 1: step += 0.25
                if extra_cost: step += extra_cost(n, net)
                nd = d + step
                key = (n, (dx, dy))
                if nd < dist.get(key, 1e18):
                    dist[key] = nd; prev[key] = (c, dirn)
                    heapq.heappush(pq, (nd, n, (dx, dy)))
            if allow_jumpers and self.via_ok(c, net):
                for (dx, dy) in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    for k in range(2, getattr(self, 'max_jump', 8) + 1):
                        n = (c[0] + dx * k, c[1] + dy * k)
                        if not (1 <= n[0] <= self.W - 1 and 1 <= n[1] <= self.H - 1): break
                        mid_pad = any((c[0] + dx * j, c[1] + dy * j) in self.pad_at for j in range(1, k))
                        if mid_pad: continue
                        if not self.via_ok(n, net): continue
                        nd = d + 30.0 + k
                        key = (n, (dx * 10, dy * 10))
                        if nd < dist.get(key, 1e18):
                            dist[key] = nd; prev[key] = (c, dirn)
                            heapq.heappush(pq, (nd, n, (dx * 10, dy * 10)))
        return None

    # --------------------------------------------------------------- DRC
    def copper_shapes(self):
        shapes = []   # (net, p1, p2, r, kind, info)
        for p in self.pads:
            a, b, r = p.capsule()
            shapes.append((p.net or ('NC:' + p.ref + p.pin), a, b, r, 'pad', f'{p.ref}.{p.pin}'))
        for (net, a, b, w) in self.tracks:
            shapes.append((net, (a[0] * G, a[1] * G), (b[0] * G, b[1] * G), w / 2, 'track', f'{a}-{b}'))
        return shapes

    def drc(self, clearance=CLR):
        sh = self.copper_shapes()
        viol = []
        bins = defaultdict(list)
        for i, s in enumerate(sh):
            xs = (s[1][0], s[2][0]); ys = (s[1][1], s[2][1])
            for bx in range(int(min(xs) // 6) - 1, int(max(xs) // 6) + 2):
                for by in range(int(min(ys) // 6) - 1, int(max(ys) // 6) + 2):
                    bins[(bx, by)].append(i)
        checked = set(); min_gap = 1e9
        for lst in bins.values():
            for i, j in itertools.combinations(lst, 2):
                if (i, j) in checked: continue
                checked.add((i, j))
                a, b = sh[i], sh[j]
                if a[0] == b[0]: continue
                gap = seg_seg_dist(a[1], a[2], b[1], b[2]) - a[3] - b[3]
                min_gap = min(min_gap, gap)
                if gap < clearance - 1e-6:
                    viol.append((gap, a[0], a[5], b[0], b[5]))
        # borde de tarjeta
        for s in sh:
            for pt in (s[1], s[2]):
                if pt[0] - s[3] < 1.0 or pt[1] - s[3] < 1.0 or pt[0] + s[3] > self.W * G - 1.0 or pt[1] + s[3] > self.H * G - 1.0:
                    viol.append((-1, s[0], s[5], 'BORDE', ''))
        return viol, min_gap

    def connectivity(self, expected_nets):
        sh = self.copper_shapes()
        parent = list(range(len(sh)))
        def find(i):
            while parent[i] != i:
                parent[i] = parent[parent[i]]; i = parent[i]
            return i
        by_net = defaultdict(list)
        for i, s in enumerate(sh): by_net[s[0]].append(i)
        for net, idx in by_net.items():
            for i, j in itertools.combinations(idx, 2):
                a, b = sh[i], sh[j]
                if seg_seg_dist(a[1], a[2], b[1], b[2]) - a[3] - b[3] <= 0.01:
                    parent[find(i)] = find(j)
        # puentes de alambre
        pad_index = {}
        for i, s in enumerate(sh):
            if s[4] == 'pad': pad_index.setdefault((round(s[1][0], 3), round(s[1][1], 3)), []).append(i)
        for (net, a, b) in self.jumpers:
            ia = pad_index[(round(a[0] * G, 3), round(a[1] * G, 3))][0]
            ib = pad_index[(round(b[0] * G, 3), round(b[1] * G, 3))][0]
            parent[find(ia)] = find(ib)
        problems = []
        for net in expected_nets:
            pads = [i for i, s in enumerate(sh) if s[0] == net and s[4] == 'pad' and not s[5].startswith('JP')]
            roots = {find(i) for i in pads}
            if len(roots) > 1:
                groups = defaultdict(list)
                for i in pads: groups[find(i)].append(sh[i][5])
                problems.append((net, list(groups.values())))
        return problems

    # ---------------------------------------------- cuerpos (lado componentes)
    def body_boxes(self):
        boxes = {}
        for ref, d in self.parts.items():
            body = FOOTPRINTS[d['fp']]['body']
            if body is None: continue
            kind = body[0]
            if kind == 'circle':
                cx, cy, r = body[1], body[2], body[3]
                x0, y0, x1, y1 = cx - r, cy - r, cx + r, cy + r
            else:
                x0, y0, x1, y1 = body[1], body[2], body[3], body[4]
            pts = [rot_xy(x, y, d['rot']) for x, y in ((x0, y0), (x1, y1))]
            xs = sorted(p[0] + d['gx'] for p in pts); ys = sorted(p[1] + d['gy'] for p in pts)
            boxes[ref] = (xs[0], ys[0], xs[1], ys[1])
        return boxes

    def body_overlaps(self, margin=0.05):
        bx = self.body_boxes(); out = []
        for a, b in itertools.combinations(bx, 2):
            fa, fb = FOOTPRINTS[self.parts[a]['fp']], FOOTPRINTS[self.parts[b]['fp']]
            if (fa.get('elevated') and self.parts[b]['fp'] in LOW_PROFILE) or \
               (fb.get('elevated') and self.parts[a]['fp'] in LOW_PROFILE):
                continue      # parte baja debajo del módulo elevado: permitido
            A, B = bx[a], bx[b]
            if A[0] < B[2] - margin and B[0] < A[2] - margin and A[1] < B[3] - margin and B[1] < A[3] - margin:
                out.append((a, b))
        return out

# ------------------------------------------------------------ geometría
def cells_on_segment(a, b):
    (x1, y1), (x2, y2) = a, b
    n = max(abs(x2 - x1), abs(y2 - y1))
    if n == 0: return [a]
    return [(x1 + (x2 - x1) * k // n, y1 + (y2 - y1) * k // n) for k in range(n + 1)]

def seg_point_dist(a, b, p):
    ax, ay = a; bx, by = b; px, py = p
    dx, dy = bx - ax, by - ay
    L = dx * dx + dy * dy
    t = 0.0 if L == 0 else max(0.0, min(1.0, ((px - ax) * dx + (py - ay) * dy) / L))
    return math.hypot(ax + t * dx - px, ay + t * dy - py)

def seg_seg_dist(a, b, c, d):
    if segs_intersect(a, b, c, d): return 0.0
    return min(seg_point_dist(a, b, c), seg_point_dist(a, b, d), seg_point_dist(c, d, a), seg_point_dist(c, d, b))

def segs_intersect(a, b, c, d):
    def orient(p, q, r): return (q[0] - p[0]) * (r[1] - p[1]) - (q[1] - p[1]) * (r[0] - p[0])
    if a == b or c == d: return False
    o1, o2, o3, o4 = orient(a, b, c), orient(a, b, d), orient(c, d, a), orient(c, d, b)
    return (o1 * o2 < 0) and (o3 * o4 < 0)

# ------------------------------------------------------------ plano de tierra
def poly_to_svg_path(geom, ox=0.0, oy=0.0, s=1.0, mirror_w=None):
    """Polígono/MultiPolígono de shapely -> atributo 'd' de SVG (usar fill-rule evenodd)."""
    from shapely.geometry import Polygon, MultiPolygon
    polys = [geom] if isinstance(geom, Polygon) else list(getattr(geom, 'geoms', []))
    out = []
    for pg in polys:
        for ring in [pg.exterior] + list(pg.interiors):
            pts = list(ring.coords)
            if len(pts) < 3: continue
            def tx(x): return ox + ((mirror_w - x) if mirror_w is not None else x) * s
            seg = ' '.join(f'{tx(x):.3f},{oy + y * s:.3f}' for x, y in pts)
            out.append('M ' + seg + ' Z')
    return ' '.join(out)

POUR_CLR = 0.6       # separación del plano de tierra a cobre ajeno (mm)
POUR_NECK = 0.6      # cuello mínimo del plano (más delgado se elimina)

def gnd_pour(board, net='GND', clearance=None, edge=1.3, spoke_w=1.0, min_neck=None):
    clearance = POUR_CLR if clearance is None else clearance
    min_neck = POUR_NECK if min_neck is None else min_neck
    """Plano de tierra: todo el cobre libre se une a GND (con alivio térmico en sus pads).
    Devuelve (pour_sin_pads, componentes) donde componentes = lista de (polígono, [pads GND dentro])."""
    from shapely.geometry import box, Point, LineString
    from shapely.ops import unary_union
    Wm, Hm = board.W * G, board.H * G
    region = box(edge, edge, Wm - edge, Hm - edge)
    obst, gpads, gtracks = [], [], []
    for p in board.pads:
        a, b, r = p.capsule()
        g = LineString([a, b]).buffer(r) if a != b else Point(a).buffer(r, 24)
        if p.net == net: gpads.append((p, g, r))
        else: obst.append(g.buffer(clearance))
    for (n, a, b, w) in board.tracks:
        A, B = (a[0] * G, a[1] * G), (b[0] * G, b[1] * G)
        g = (LineString([A, B]) if A != B else Point(A)).buffer(w / 2)
        if n == net: gtracks.append(g)
        else: obst.append(g.buffer(clearance))
    for (hx, hy, hd) in board.holes:
        obst.append(Point(hx, hy).buffer(hd / 2 + 1.2))
    O = unary_union(obst)
    pour = region.difference(O)
    pour = pour.difference(unary_union([g.buffer(clearance) for (_, g, _) in gpads]))
    pour = pour.buffer(-min_neck / 2).buffer(min_neck / 2)          # quitar astillas delgadas
    spokes = []
    for (p, g, r) in gpads:
        x, y = p.xy; L = r + clearance + 0.6
        spokes.append(box(x - L, y - spoke_w / 2, x + L, y + spoke_w / 2))
        spokes.append(box(x - spoke_w / 2, y - L, x + spoke_w / 2, y + L))
    sp = unary_union(spokes).difference(O).intersection(region)
    pour = unary_union([pour, sp])
    allg = unary_union([pour] + [g for (_, g, _) in gpads] + gtracks)
    comps = []
    polys = [allg] if allg.geom_type == 'Polygon' else list(allg.geoms)
    for pg in polys:
        inside = [p for (p, g, r) in gpads if pg.buffer(1e-3).contains(Point(p.xy))]
        comps.append((pg, inside))
    return pour, comps

# ------------------------------------------------------- arrancar y re-rutear
def _rip(board, net):
    """Quita las pistas, puentes y barrenos de puente de 'net'."""
    pad_cells = {(p.gx, p.gy) for p in board.pads if p.ref != 'JP'}
    keep = []
    for t in board.tracks:
        if t[0] == net:
            for c in cells_on_segment(t[1], t[2]):
                if c not in pad_cells and board.owner.get(c) == net: board.owner.pop(c, None)
        else: keep.append(t)
    board.tracks = keep
    board.jumpers = [j for j in board.jumpers if j[0] != net]
    vias = [p for p in board.pads if p.ref == 'JP' and p.net == net]
    if vias:
        vs = set(id(v) for v in vias)
        board.pads = [p for p in board.pads if id(p) not in vs]
        for v in vias:
            c = (v.gx, v.gy)
            if board.pad_at.get(c) is v: del board.pad_at[c]
            if board.owner.get(c) == net: board.owner.pop(c, None)
        for k in list(board.near.keys()):
            board.near[k] = [p for p in board.near[k] if id(p) not in vs]
    # re-pintar celdas que siguen siendo de pistas de otras redes (por si se cruzaban en la misma celda)
    for t in board.tracks:
        for c in cells_on_segment(t[1], t[2]): board.owner.setdefault(c, t[0])

def _blockers(board, net):
    """Rutea 'net' permitiendo pisar pistas ajenas (con costo alto) y devuelve qué redes estorban."""
    w = board.width_of(net)
    pads = [p for p in board.pads if p.net == net]
    pad_cells = {(p.gx, p.gy) for p in board.pads}
    saved_ok = board.cell_ok
    crossed = set()
    def soft_ok(c, n, ww):
        if saved_ok(c, n, ww): return True
        x, y = c
        if x < 1 or y < 1 or x > board.W - 1 or y > board.H - 1 or c in board.keepout: return False
        if c in pad_cells: return False
        o = board.owner.get(c)
        if o is None or o == n: return False      # bloqueado por cercanía a un pad: duro
        for p in board.near.get(c, ()):
            if p.net != n and board._pad_clear(p, x * G, y * G, ww) < CLR: return False
        return True
    def extra(c, n):
        o = board.owner.get(c)
        return 25.0 if (o is not None and o != n) else 0.0
    board.cell_ok = soft_ok
    try:
        tree = {(pads[0].gx, pads[0].gy)}
        tree = board._grow(tree, net)
        targets = {(p.gx, p.gy) for p in pads}
        remaining = targets - tree
        while remaining:
            path = board._dijkstra(tree, remaining, net, w, True, extra, False)
            if path is None: break
            for c in path:
                o = board.owner.get(c)
                if o is not None and o != net: crossed.add(o)
            tree |= set(path); remaining = targets - tree
    finally:
        board.cell_ok = saved_ok
    return crossed

def route_ripup(board, order, max_iter=40, allow_jumpers=True, protect=()):
    fails = [n for n in order if not board.route_net(n, allow_jumpers=allow_jumpers)]
    it = 0
    while fails and it < max_iter:
        it += 1
        net = fails.pop(0)
        bl = _blockers(board, net) - set(protect)
        for b in bl: _rip(board, b)
        _rip(board, net)
        ok = board.route_net(net, allow_jumpers=allow_jumpers)
        for b in sorted(bl, key=lambda n: sum(1 for p in board.pads if p.net == n)):
            if not board.route_net(b, allow_jumpers=allow_jumpers): fails.append(b)
        if not ok: fails.append(net)
        fails = list(dict.fromkeys(fails))
    return fails


def gnd_groups(board, comps, net='GND'):
    """Agrupa las islas de tierra que ya están unidas por puentes de alambre.
    Devuelve lista de (lista_de_polígonos, lista_de_pads) ordenada de mayor a menor."""
    from shapely.geometry import Point
    idx = {}
    for k, (pg, ins) in enumerate(comps):
        for p in ins: idx[(p.gx, p.gy)] = k
    parent = list(range(len(comps)))
    def find(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]; i = parent[i]
        return i
    for (n, a, c) in board.jumpers:
        if n != net: continue
        ka, kc = idx.get(tuple(a)), idx.get(tuple(c))
        if ka is None or kc is None:      # extremo del puente dentro de un plano (sin pad registrado)
            for k, (pg, ins) in enumerate(comps):
                if ka is None and pg.buffer(0.01).contains(Point(a[0] * G, a[1] * G)): ka = k
                if kc is None and pg.buffer(0.01).contains(Point(c[0] * G, c[1] * G)): kc = k
        if ka is not None and kc is not None: parent[find(ka)] = find(kc)
    groups = {}
    for k, (pg, ins) in enumerate(comps):
        if not ins: continue
        r = find(k)
        g = groups.setdefault(r, ([], []))
        g[0].append(pg); g[1].extend(ins)
    return sorted(groups.values(), key=lambda g: (len(g[1]), sum(x.area for x in g[0])), reverse=True)

def connect_gnd_islands(board, net='GND', rounds=30):
    """Une cada isla del plano de tierra con la principal: rutea desde los pads de la isla
    hasta CUALQUIER celda dentro del plano principal (con puentes si hace falta)."""
    from shapely.geometry import Point
    from shapely.prepared import prep
    from shapely.ops import unary_union
    w = board.width_of(net)
    for _ in range(rounds):
        pour, comps = gnd_pour(board)
        groups = gnd_groups(board, comps, net)
        if len(groups) <= 1:
            board.max_jump = 8
            return 0, pour, comps
        main = prep(unary_union(groups[0][0]).buffer(-(w / 2 + 0.15)))
        targets = set()
        for x in range(1, board.W):
            for y in range(1, board.H):
                if main.contains(Point(x * G, y * G)) and board.cell_ok((x, y), net, w): targets.add((x, y))
        progressed = False
        for (polys, ins) in groups[1:]:
            src = board._grow({(p.gx, p.gy) for p in ins}, net)
            if src & targets: continue
            path = board._dijkstra(src, targets, net, w, True, None, True)
            if path is None or len(path) < 2: continue
            board.commit_path(net, path, w); progressed = True
            break
        if not progressed:
            if getattr(board, 'max_jump', 8) < 16:      # último recurso: puentes más largos
                board.max_jump = 16
                continue
            board.max_jump = 8
            return len(groups) - 1, pour, comps
    board.max_jump = 8
    pour, comps = gnd_pour(board)
    return len(gnd_groups(board, comps, net)) - 1, pour, comps


def fix_gnd_islands(board, net='GND'):
    """Para cada isla de tierra que connect_gnd_islands no pudo unir: busca qué redes la
    encierran (ruteo 'suave' que puede pisar pistas ajenas), las arranca, tiende una pista
    de GND desde la isla hasta el plano principal y vuelve a rutear esas redes.
    Acepta el cambio solo si quedan menos islas. Devuelve (islas, tablero)."""
    import copy
    from shapely.geometry import Point
    from shapely.prepared import prep
    from shapely.ops import unary_union
    for _ in range(4):
        pour, comps = gnd_pour(board)
        groups = gnd_groups(board, comps, net)
        if len(groups) <= 1:
            return 0, board
        w = board.width_of(net)
        main = prep(unary_union(groups[0][0]).buffer(-(w / 2 + 0.15)))
        targets = {(x, y) for x in range(1, board.W) for y in range(1, board.H) if main.contains(Point(x * G, y * G))}
        improved = False
        for (polys, ins) in groups[1:]:
            pad_cells = {(p.gx, p.gy) for p in board.pads}
            saved = board.cell_ok
            def soft_ok(c, n, ww):
                if saved(c, n, ww): return True
                x, y = c
                if x < 1 or y < 1 or x > board.W - 1 or y > board.H - 1 or c in pad_cells: return False
                o = board.owner.get(c)
                if o is None or o == n: return False
                for p in board.near.get(c, ()):
                    if p.net != n and board._pad_clear(p, x * G, y * G, ww) < CLR: return False
                return True
            def extra(c, n):
                o = board.owner.get(c); return 25.0 if (o is not None and o != n) else 0.0
            src = board._grow({(p.gx, p.gy) for p in ins}, net)
            board.cell_ok = soft_ok
            try:
                path = board._dijkstra(src, targets, net, w, True, extra, False)
            finally:
                board.cell_ok = saved
            if not path: continue
            crossed = {board.owner.get(c) for c in path} - {None, net, '__NC__'}
            trial = copy.deepcopy(board)
            for n in crossed: _rip(trial, n)
            src = trial._grow({(p.gx, p.gy) for p in ins}, net)
            tg = {c for c in targets if trial.cell_ok(c, net, w)}
            p2 = trial._dijkstra(src, tg, net, w, True, None, True)
            if not p2: continue
            trial.commit_path(net, p2, w)
            ok = all([trial.route_net(n, allow_jumpers=True) for n in sorted(crossed)])
            if not ok: continue
            isl, _, _ = connect_gnd_islands(trial, net)
            if isl < len(groups) - 1 and not trial.drc()[0]:
                board = trial; improved = True
                break
        if not improved:
            break
    pour, comps = gnd_pour(board)
    return len(gnd_groups(board, comps, net)) - 1, board

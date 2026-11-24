"""
show_place.py — Vista rápida de la colocación (sin rutear): pads, cuerpos y
"ratsnest" (árbol mínimo por red) para ajustar PLACE en gen_pcb.py.
  python show_place.py [salida.png]
"""
import sys, math, itertools
import matplotlib; matplotlib.use('Agg')
import matplotlib.pyplot as plt
import gen_pcb
from pcb_lib import FOOTPRINTS

b = gen_pcb.build()
fig, ax = plt.subplots(figsize=(17, 11.5))
ax.set_xlim(-1, b.W + 1); ax.set_ylim(b.H + 1, -1); ax.set_aspect('equal')
ax.add_patch(plt.Rectangle((0, 0), b.W, b.H, fill=False, lw=1.5))
for ref, (x0, y0, x1, y1) in b.body_boxes().items():
    el = FOOTPRINTS[b.parts[ref]['fp']].get('elevated')
    ax.add_patch(plt.Rectangle((x0, y0), x1 - x0, y1 - y0, fill=False, lw=0.8,
                               ls='--' if el else '-', ec='#1f5fbf' if el else '#888'))
    ax.text((x0 + x1) / 2, (y0 + y1) / 2, ref, fontsize=8, ha='center', va='center', color='#1f5fbf', weight='bold')
pal = itertools.cycle(['#e6194b', '#3cb44b', '#4363d8', '#f58231', '#911eb4', '#2bb', '#f032e6', '#9b0',
                       '#008080', '#9a6324', '#800000', '#808000', '#000075', '#e377c2'])
nets = {}
for p in b.pads:
    if p.net: nets.setdefault(p.net, []).append((p.gx, p.gy))
cols = {}
for net, pts in nets.items():
    col = cols.setdefault(net, next(pal))
    # árbol de expansión mínima (Prim)
    if len(pts) < 2: continue
    inT = {0}; edges = []
    while len(inT) < len(pts):
        best = None
        for i in inT:
            for j in range(len(pts)):
                if j in inT: continue
                d = math.dist(pts[i], pts[j])
                if best is None or d < best[0]: best = (d, i, j)
        inT.add(best[2]); edges.append((pts[best[1]], pts[best[2]]))
    for a, c in edges:
        ax.plot([a[0], c[0]], [a[1], c[1]], '-', color=col, lw=0.9 if net != 'GND' else 0.5,
                alpha=0.75 if net != 'GND' else 0.35)
for p in b.pads:
    ax.add_patch(plt.Circle((p.gx, p.gy), 0.36, color=cols.get(p.net, '#ccc'), ec='k', lw=0.4))
    ax.text(p.gx, p.gy + 0.5, (p.net or '')[:5], fontsize=4.5, ha='center', va='top')
for (hx, hy, hd) in b.holes:
    ax.add_patch(plt.Circle((hx / 2.54, hy / 2.54), hd / 2 / 2.54, fill=False, color='k'))
ax.set_xticks(range(0, b.W + 1, 2)); ax.set_yticks(range(0, b.H + 1, 2)); ax.grid(alpha=0.25)
fig.tight_layout(); fig.savefig(sys.argv[1] if len(sys.argv) > 1 else '/tmp/place.png', dpi=90)
seen = {}
for p in b.pads:
    k = (p.gx, p.gy)
    if k in seen: print('PADS EMPALMADOS', p.ref, p.pin, 'con', seen[k])
    seen[k] = f'{p.ref}.{p.pin}'
print('Cuerpos que se enciman:', b.body_overlaps())

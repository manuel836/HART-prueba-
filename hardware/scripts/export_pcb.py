"""
export_pcb.py — Toma la PCB ruteada (pickle que deja gen_pcb.py), calcula el plano de
tierra definitivo, reserva un hueco para el texto en cobre, verifica todo y escribe
../pcb_ruteada.json (lo que leen render_pcb.py y gen_planos_pdf.py).

  python export_pcb.py /tmp/pcb.pkl
"""
import sys, json, pickle
from shapely.geometry import box
from pcb_lib import G, gnd_pour, gnd_groups

TEXT = 'HART DIY v2.0'
TEXT_SIZE = 3.6                       # mm (altura de la fuente)
TEXT_W, TEXT_H = 31.0, 4.2            # caja que ocupa el texto (mm)

def text_spot(pour, Wmm, Hmm, margin=1.0, ring=2.5):
    """Rectángulo dentro del plano de tierra con un anillo de plano alrededor (para que
    quitar el hueco del texto no parta el plano). Prefiere la mitad inferior izquierda."""
    cands = []
    y = Hmm - TEXT_H - 3.0
    while y > 3.0:
        x = 3.0
        while x + TEXT_W < Wmm - 3.0:
            r = box(x, y, x + TEXT_W, y + TEXT_H)
            if pour.contains(r.buffer(margin + ring)):
                cands.append((abs(x - 6.0) + abs(Hmm - y) * 0.5, x, y))
            x += 1.0
        y -= 1.0
    if not cands:
        return None
    _, x, y = min(cands)
    return x, y

def drop_floating(b, pour):
    """Quita los pedazos del plano que no tocan ningún pad o pista de GND (cobre flotante)."""
    from shapely.geometry import Point, LineString
    from shapely.ops import unary_union
    g = []
    for p in b.pads:
        if p.net == 'GND':
            a, c, r = p.capsule()
            g.append((LineString([a, c]).buffer(r + 0.05) if a != c else Point(a).buffer(r + 0.05)))
    for (n, a, c, w) in b.tracks:
        if n == 'GND':
            A, C = (a[0] * G, a[1] * G), (c[0] * G, c[1] * G)
            g.append((LineString([A, C]) if A != C else Point(A)).buffer(w / 2 + 0.05))
    gu = unary_union(g)
    pieces = [pour] if pour.geom_type == 'Polygon' else list(pour.geoms)
    keep = [pc for pc in pieces if pc.intersects(gu)]
    return unary_union(keep), len(pieces) - len(keep)

def export(b, path='../pcb_ruteada.json', route_nets=None):
    pour, comps = gnd_pour(b)
    groups = gnd_groups(b, comps)
    pour, n_float = drop_floating(b, pour)
    Wmm, Hmm = b.W * G, b.H * G
    spot = text_spot(pour, Wmm, Hmm)
    text = None
    if spot:
        x, y = spot
        pour = pour.difference(box(x - 1.0, y - 1.0, x + TEXT_W + 1.0, y + TEXT_H + 1.0))
        text = dict(s=TEXT, x=x, y=y, w=TEXT_W, h=TEXT_H, size=TEXT_SIZE)
    # puentes de alambre: A1..An de arriba-izquierda a abajo-derecha
    jumpers = sorted(b.jumpers, key=lambda j: (min(j[1][1], j[2][1]), min(j[1][0], j[2][0])))
    data = {'W': b.W, 'H': b.H, 'grid_mm': G, 'holes': b.holes, 'parts': b.parts,
            'pads': [dict(ref=p.ref, pin=p.pin, net=p.net, gx=p.gx, gy=p.gy, shape=list(p.shape), drill=p.drill) for p in b.pads],
            'tracks': [dict(net=n, a=list(a), b=list(c), w=w) for (n, a, c, w) in b.tracks],
            'jumpers': [dict(name=f'A{i + 1}', net=n, a=list(a), b=list(c)) for i, (n, a, c) in enumerate(jumpers)],
            'pour_wkt': pour.wkt, 'text': text}
    viol, gap = b.drc()
    nets = route_nets or sorted({p.net for p in b.pads if p.net and p.net != 'GND' and p.ref != 'JP'})
    try:
        prob = b.connectivity(nets)
    except KeyError as e:
        prob = [f'no evaluable: {e}']
    stats = dict(jumpers=len(jumpers), gnd_islands=len(groups) - 1, floating_pour_removed=n_float, drc_violations=len(viol),
                 min_gap_mm=round(gap, 2), connectivity='OK' if not prob else prob,
                 body_overlaps=b.body_overlaps(), text_placed=bool(text),
                 board_mm=(round(Wmm, 1), round(Hmm, 1)),
                 track_len_mm=round(sum(((a[0] - c[0]) ** 2 + (a[1] - c[1]) ** 2) ** 0.5 for (_, a, c, _) in b.tracks) * G))
    data['stats'] = stats
    json.dump(data, open(path, 'w'), indent=1)
    return stats

if __name__ == '__main__':
    b = pickle.load(open(sys.argv[1] if len(sys.argv) > 1 else '/tmp/pcb.pkl', 'rb'))
    st = export(b)
    for k, v in st.items():
        print(f'{k:15s}: {v}')

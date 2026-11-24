"""gen_wiring.py — Diagramas de conexión v2: los 4 modos de la placa "todo en uno"."""
import schemdraw
import schemdraw.elements as elm
import cairosvg

RED, BLK, BLU = '#c01c28', '#222222', '#1a5fb4'

def box(d, x0, y0, x1, y1, text, fs=10, lw=1.2, color='black', fill=None):
    d.add(elm.Line(lw=lw, color=color).at((x0, y0)).to((x1, y0)))
    d.add(elm.Line(lw=lw, color=color).at((x1, y0)).to((x1, y1)))
    d.add(elm.Line(lw=lw, color=color).at((x1, y1)).to((x0, y1)))
    d.add(elm.Line(lw=lw, color=color).at((x0, y1)).to((x0, y0)))
    if text:
        d.add(elm.Label().at(((x0 + x1) / 2, (y0 + y1) / 2)).label(text, fontsize=fs, color=color))

def label(d, xy, txt, fs=9, ha='left', va='center', color='black'):
    d.add(elm.Label().at(xy).label(txt, fontsize=fs, halign=ha, valign=va, color=color))

def wire(d, pts, color=BLK, lw=1.8):
    for a, b in zip(pts, pts[1:]):
        d.add(elm.Line(color=color, lw=lw).at(a).to(b))

def board(d, x, y, settings):
    """Placa (caja) con bornes. Devuelve los puntos de conexión."""
    box(d, x, y, x + 6.0, y - 5.0, '', lw=2.0)
    label(d, (x + 3.0, y - 0.55), 'Placa HART DIY v2', 10, ha='center')
    label(d, (x + 0.5, y - 2.9), settings, 8, va='top', color=BLU)
    P = {'LP': (x, y - 1.2), 'LN': (x, y - 2.2), 'FP': (x + 1.6, y - 5.0), 'COM': (x + 3.2, y - 5.0), 'USB': (x + 6.0, y - 1.6)}
    for k, (px, py) in P.items():
        d.add(elm.Dot(open=True, radius=0.11).at((px, py)))
    label(d, (x + 0.22, y - 1.2), 'LAZO+', 8)
    label(d, (x + 0.22, y - 2.2), 'LAZO−', 8)
    label(d, (x + 1.6, y - 4.62), 'J3 +', 8, ha='center')
    label(d, (x + 3.2, y - 4.62), 'COM', 8, ha='center')
    label(d, (x + 5.8, y - 1.6), 'USB', 8, ha='right')
    return P

def transmitter(d, x, y, txt='Transmisor\nHART 2 hilos'):
    box(d, x, y, x + 3.2, y - 2.6, txt, 9)
    P = {'+': (x + 3.2, y - 0.7), '-': (x + 3.2, y - 1.9)}
    label(d, (x + 2.9, y - 0.7), '+', 10, ha='right')
    label(d, (x + 2.9, y - 1.9), '−', 10, ha='right')
    return P

def powerbank(d, x, y):
    box(d, x, y, x + 2.6, y - 1.4, 'Power\nbank', 9)
    return (x, y - 0.7)

with schemdraw.Drawing(show=False) as d:
    d.config(unit=2.4, fontsize=10)
    # ================= 1) ALIMENTAR con power bank =================
    X, Y = 0.0, 0.0
    label(d, (X, Y + 1.4), '1) ALIMENTAR (banco, power bank): la placa da 24 V y los 250 Ω', 12)
    t = transmitter(d, X, Y - 0.6)
    b = board(d, X + 6.2, Y, 'JP1 BOOST: puesto\nSW1-2 ARMAR 24V: ON\nJP2: quitado\n→ comando "power on"')
    pb = powerbank(d, X + 13.4, Y - 0.9)
    wire(d, [t['+'], (X + 4.6, t['+'][1]), (X + 4.6, b['LP'][1]), b['LP']], RED)
    wire(d, [t['-'], (X + 5.0, t['-'][1]), (X + 5.0, b['LN'][1]), b['LN']], BLK)
    wire(d, [b['USB'], pb], BLK, 1.2)
    label(d, (X, Y - 5.9), 'Sin resistencia externa: R22 (240 Ω) + shunt (10 Ω) van en la placa.\n'
                           'La placa mide los mA y el voltaje en bornes. LED1 rojo = 24 V en bornes.\n'
                           'Para calibrar mA: multímetro en serie en el cable +.', 8.5, va='top')

    # ================= 2) FUENTE EXTERNA =================
    X, Y = 17.5, 0.0
    label(d, (X, Y + 1.4), '2) FUENTE EXTERNA (banco, tu fuente de 24 V): sin resistencia', 12)
    t = transmitter(d, X, Y - 0.6)
    b = board(d, X + 6.2, Y, 'JP1: quitado (o puesto:\n  gana la fuente mayor)\nSW1-2 ARMAR 24V: ON\n→ "power on"')
    pb = powerbank(d, X + 13.4, Y - 0.9)
    wire(d, [b['USB'], pb], BLK, 1.2)
    wire(d, [t['+'], (X + 4.6, t['+'][1]), (X + 4.6, b['LP'][1]), b['LP']], RED)
    wire(d, [t['-'], (X + 5.0, t['-'][1]), (X + 5.0, b['LN'][1]), b['LN']], BLK)
    box(d, X + 3.4, Y - 6.2, X + 6.6, Y - 7.6, 'Fuente\n24 V DC (20–30 V)', 8.5)
    wire(d, [(X + 6.6, Y - 6.6), (X + 7.8, Y - 6.6), b['FP']], RED)
    wire(d, [(X + 6.6, Y - 7.2), (X + 9.4, Y - 7.2), b['COM']], BLK)
    label(d, (X + 6.75, Y - 6.35), '+', 9)
    label(d, (X + 6.75, Y - 6.95), '−', 9)
    label(d, (X, Y - 8.2), 'D8 protege contra polaridad invertida. Máximo 30 V.', 8.5, va='top')

    # ================= 3) LAZO vivo (planta) =================
    X, Y = 0.0, -11.0
    label(d, (X, Y + 1.4), '3) LAZO (planta): en paralelo con un lazo que ya tiene fuente y resistencia', 12)
    box(d, X, Y - 0.2, X + 3.4, Y - 3.4, 'Tarjeta AI\nDCS / PLC\n24 V + 250 Ω', 9)
    t = transmitter(d, X + 11.0, Y - 7.0, 'Transmisor\nen campo')
    wire(d, [(X + 3.4, Y - 0.8), (X + 15.0, Y - 0.8), (X + 15.0, t['+'][1]), t['+']], RED)
    wire(d, [(X + 3.4, Y - 2.8), (X + 4.4, Y - 2.8), (X + 4.4, Y - 10.2), (X + 15.6, Y - 10.2), (X + 15.6, t['-'][1]), t['-']], BLK)
    label(d, (X + 6.0, Y - 0.45), 'clemas del lazo', 8, ha='center')
    b = board(d, X + 5.6, Y - 1.6, 'SW1-2 ARMAR 24V: OFF\nJP2: quitado\n(el relevador no puede\n cerrar)')
    d.add(elm.Dot().at((X + 4.9, Y - 0.8))); d.add(elm.Dot().at((X + 4.4, Y - 3.8)))
    wire(d, [(X + 4.9, Y - 0.8), (X + 4.9, b['LP'][1]), b['LP']], RED, 1.4)
    wire(d, [(X + 4.4, Y - 3.8), b['LN']], BLK, 1.4)
    pb = powerbank(d, X + 12.3, Y - 2.5)
    wire(d, [b['USB'], pb], BLK, 1.2)
    label(d, (X + 18.0 - 0.6, Y - 1.2), '• En el cuarto de control o gabinete de clemas\n   (área segura). NUNCA en área clasificada ni del\n'
                                         '   lado de campo de una barrera IS.\n• Con autorización y avisando a operación.\n'
                                         '• Empieza en modo ESCUCHA (no transmite).\n• Si mide voltaje en bornes, el firmware se\n'
                                         '   niega a alimentar (enclavamiento).\n• Para escribir: lazo en manual / bypass.',
          8.5, va='top')

    # ================= 4) 4 HILOS =================
    X, Y = 0.0, -24.0
    label(d, (X, Y + 1.4), '4) TRANSMISOR DE 4 HILOS con salida activa (banco)', 12)
    box(d, X, Y - 0.6, X + 3.4, Y - 3.6, 'Transmisor\n4 hilos\n(salida activa)', 9)
    box(d, X + 0.4, Y - 4.4, X + 3.0, Y - 5.6, 'su alimentación\n(120 VCA / 24 VCD)', 7.5)
    d.add(elm.Line(ls='--').at((X + 1.7, Y - 3.6)).to((X + 1.7, Y - 4.4)))
    label(d, (X + 3.55, Y - 1.2), 'mA+', 8)
    label(d, (X + 3.55, Y - 3.0), 'mA−', 8)
    b = board(d, X + 6.2, Y, 'JP2 "4 HILOS": PUESTO\nSW1-2 ARMAR 24V: OFF\nJP1: indistinto')
    wire(d, [(X + 3.4, Y - 1.2), b['LP']], RED)
    wire(d, [(X + 3.4, Y - 3.0), (X + 4.8, Y - 3.0), (X + 4.8, Y - 6.2), (b['COM'][0], Y - 6.2), b['COM']], BLK)
    pb = powerbank(d, X + 13.4, Y - 0.9)
    wire(d, [b['USB'], pb], BLK, 1.2)
    label(d, (X, Y - 6.8), 'mA+ a LAZO+ y mA− a COM (J3). La corriente pasa por R22 + shunt (250 Ω) y la placa\n'
                           'habla HART y mide los mA. LAZO− queda libre. Quita JP2 al terminar.', 8.5, va='top')

    # ================= tabla resumen =================
    X, Y = 17.5, -24.0
    label(d, (X, Y + 1.4), 'Resumen de interruptores y puentes', 12)
    rows = [('Modo', 'SW1-2 ARMAR', 'JP1 BOOST', 'JP2 4 HILOS', 'Comando'),
            ('ALIMENTAR', 'ON', 'puesto', 'quitado', 'power on'),
            ('FUENTE EXT', 'ON', 'quitado*', 'quitado', 'power on'),
            ('LAZO (planta)', 'OFF', '—', 'quitado', '(ninguno)'),
            ('4 HILOS', 'OFF', '—', 'PUESTO', '(ninguno)')]
    cols = [0.0, 3.2, 5.9, 8.4, 11.1]
    for i, r in enumerate(rows):
        for j, c in enumerate(r):
            label(d, (X + cols[j], Y - 0.4 - i * 0.75), c, 9 if i else 9.5, color='black' if i else BLU)
    label(d, (X, Y - 4.6), '* con JP1 puesto también funciona: el OR de diodos usa la fuente mayor.\n'
                           'SW1-1 ESCRITURA: OFF salvo cuando de verdad vayas a escribir (candado físico).\n'
                           'Power bank: cualquiera de 5 V / 1 A o más, por el USB del ESP32.\n'
                           'Laptop por USB: que esté desconectada de su cargador (equipo flotante).', 8.5, va='top')
    d.save('../conexiones_v2.svg')

cairosvg.svg2png(url='../conexiones_v2.svg', write_to='../conexiones_v2.png', output_width=2600, background_color='white')
cairosvg.svg2pdf(url='../conexiones_v2.svg', write_to='../conexiones_v2.pdf')
print('ok')

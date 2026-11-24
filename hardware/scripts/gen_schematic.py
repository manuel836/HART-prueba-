"""
gen_schematic.py — Esquemático del comunicador HART DIY v2 "todo en uno" (schemdraw), 2 hojas:
  ../esquematico_1.(svg|png|pdf)  front-end HART (receptor, transmisor, VREF)
  ../esquematico_2.(svg|png|pdf)  alimentación del lazo 24 V, relevador de modo, medición y ESP32
  pip install schemdraw cairosvg
"""
import schemdraw
import schemdraw.elements as elm
import cairosvg

FECHA = '2026-11-24'

def pin(d, xy, txt, dx=0.15, dy=0.15, ha='left'):
    d.add(elm.Label().at((xy[0] + dx, xy[1] + dy)).label(txt, fontsize=8, color='#b22', halign=ha))

def tag(d, direction, text, at=None, rev=False):
    w = 0.42 + 0.2 * len(text)
    t = elm.Tag(width=w)
    t = getattr(t, direction)()
    if at is not None: t = t.at(at)
    if rev: t = t.reverse()
    return d.add(t.label(text, fontsize=10))

def tp(d, xy, name, ofs=(0.25, 0.35)):
    d.add(elm.Dot(open=True, radius=0.12).at(xy))
    d.add(elm.Label().at((xy[0] + ofs[0], xy[1] + ofs[1])).label(name, fontsize=8, color='#1a5fb4', halign='left'))

def note(d, xy, txt, size=9, color='black'):
    d.add(elm.Label().at(xy).label(txt, fontsize=size, halign='left', valign='top', color=color))

def save(d, out):
    d.save(out + '.svg')
    cairosvg.svg2png(url=out + '.svg', write_to=out + '.png', output_width=2600, background_color='white')
    cairosvg.svg2pdf(url=out + '.svg', write_to=out + '.pdf')

# ============================================================= HOJA 1: front-end
with schemdraw.Drawing(show=False) as d:
    d.config(unit=2.4, fontsize=10, lw=1.1)
    TITLE_Y = 6.8
    d.add(elm.Label().at((-1.0, TITLE_Y)).label('A) ENTRADA AL LAZO (aislada en DC por C1 y C2)', fontsize=11, halign='left'))
    d.add(elm.Dot(open=True).at((0, 2)).label('LAZO+\nJ1-1', loc='left'))
    d.add(elm.Resistor().right().at((0, 2)).label('R1\n100Ω', loc='top'))
    d.add(elm.Capacitor().right().label('C1\n2.2µF ≥100V\nfilm', loc='top'))
    la = d.add(elm.Dot()); LA = la.center
    d.add(elm.Dot(open=True).at((0, -2.6)).label('LAZO−\nJ1-2', loc='left'))
    d.add(elm.Resistor().right().at((0, -2.6)).label('R2\n100Ω', loc='bottom'))
    c2 = d.add(elm.Capacitor().right().label('C2\n2.2µF ≥100V\nfilm', loc='bottom'))
    d.add(elm.Line().right(0.8).at(c2.end)); d.add(elm.Ground())
    x3 = (LA[0] + 1.4, LA[1]); x4 = (LA[0] + 3.0, LA[1]); x5 = (LA[0] + 4.6, LA[1])
    d.add(elm.Line().right().at(LA).to(x5))
    for xy in (x3, x4, x5): d.add(elm.Dot().at(xy))
    d.add(elm.Resistor().down(3.2).at(x3).label('R3\n47k', loc='bottom')); d.add(elm.Ground())
    d.add(elm.Diode().down(1.6).at(x4).label('D1', loc='bottom', fontsize=9))
    d.add(elm.Diode().down(1.6).label('D2', loc='bottom', fontsize=9)); d.add(elm.Ground())
    base5 = (x5[0], x5[1] - 3.2)
    d.add(elm.Diode().up(1.6).at(base5).label('D3', loc='bottom', fontsize=9))
    d.add(elm.Diode().up(1.6).label('D4', loc='bottom', fontsize=9))
    d.add(elm.Ground().at(base5))
    d.add(elm.Line().right(1.6).at(x5)); tag(d, 'right', 'LOOP_A')
    tp(d, (x5[0] + 0.9, x5[1]), 'TP5', ofs=(-0.2, 0.3))
    note(d, (LA[0] + 1.0, LA[1] - 6.9), 'D1..D4 = 1N4148: recortan LOOP_A a ±1.2 V aprox.\n'
         'LAZO+ / LAZO− son los mismos bornes que usa la hoja 2\n(relevador K1, divisores de medición).', 8)

    bx, by = 19.5, 2.0
    d.add(elm.Label().at((bx - 2.0, TITLE_Y)).label('B) RECEPTOR: pasa-banda 480 Hz–4 kHz, ganancia ≈ 2.7', fontsize=11, halign='left'))
    tag(d, 'left', 'LOOP_A', at=(bx, by), rev=True)
    d.add(elm.Capacitor().right().at((bx, by)).label('C3\n10nF', loc='bottom'))
    d.add(elm.Resistor().right().label('R4\n33k', loc='bottom'))
    inv = d.add(elm.Dot()); INV = inv.center
    op = d.add(elm.Opamp(leads=True, sign=True).anchor('in1').at(INV).right().label('U1A\nMCP6002', loc='center', fontsize=9))
    pin(d, op.in1, '2', dx=-0.45, dy=0.05); pin(d, op.in2, '3', dx=-0.45, dy=0.05); pin(d, op.out, '1', dx=0.05, dy=0.1)
    d.add(elm.Line().left(0.6).at(op.in2)); tag(d, 'left', 'VREF')
    d.add(elm.Line().up(1.4).at(INV)); fb1 = (INV[0], INV[1] + 1.4)
    d.add(elm.Resistor().right().at(fb1).to((op.out[0], fb1[1])).label('R5  100k', loc='top'))
    d.add(elm.Line().down().at((op.out[0], fb1[1])).to(op.out))
    d.add(elm.Line().up(1.3).at(fb1)); fb2 = (fb1[0], fb1[1] + 1.3)
    d.add(elm.Capacitor().right().at(fb2).to((op.out[0], fb2[1])).label('C4  390pF C0G', loc='top'))
    d.add(elm.Line().down().at((op.out[0], fb2[1])).to((op.out[0], fb1[1])))
    d.add(elm.Dot().at((op.out[0], fb1[1]))); d.add(elm.Dot().at(op.out))
    d.add(elm.Resistor().right().at(op.out).label('R6\n1k', loc='bottom'))
    adc = d.add(elm.Dot())
    d.add(elm.Capacitor().down().at(adc.center).label('C5\n10nF', loc='bottom')); d.add(elm.Ground())
    d.add(elm.Line().right(1.6).at(adc.center)); tag(d, 'right', 'ADC_RX')
    d.add(elm.Dot().at((adc.center[0] + 0.8, adc.center[1])))
    d.add(elm.Line(ls=':').at((adc.center[0] + 0.8, adc.center[1])).up(1.1))
    tp(d, (adc.center[0] + 0.8, adc.center[1] + 1.22), 'TP1', ofs=(0.25, 0.1))
    note(d, (adc.center[0] + 1.75, adc.center[1] - 0.45), '→ GPIO34', 9)

    cx, cy = 1.5, -12.5
    d.add(elm.Label().at((-1.0, cy + 5.4)).label('C) TRANSMISOR: DAC → Sallen-Key 5 kHz → switch → lazo (≈500 mVpp)', fontsize=11, halign='left'))
    tag(d, 'left', 'DAC_TX', at=(cx, cy), rev=True)
    note(d, (cx - 2.6, cy - 0.45), '← GPIO25', 9)
    d.add(elm.Resistor().right().at((cx, cy)).label('R7\n10k', loc='bottom'))
    s1 = d.add(elm.Dot()); S1 = s1.center
    d.add(elm.Resistor().right().label('R8\n10k', loc='bottom'))
    s2 = d.add(elm.Dot()); S2 = s2.center
    d.add(elm.Capacitor().down().at(S2).label('C7\n2.2nF', loc='bottom')); d.add(elm.Ground())
    d.add(elm.Line().right(0.9).at(S2))
    opb = d.add(elm.Opamp(leads=True, sign=True).anchor('in2').right().label('U1B\nMCP6002', loc='center', fontsize=9))
    pin(d, opb.in2, '5', dx=-0.45, dy=0.05); pin(d, opb.in1, '6', dx=-0.45, dy=0.05); pin(d, opb.out, '7', dx=0.05, dy=0.1)
    xo = opb.out[0] + 0.6
    d.add(elm.Line().up(0.8).at(opb.in1)); f1 = (opb.in1[0], opb.in1[1] + 0.8)
    d.add(elm.Line().right().at(f1).to((xo, f1[1]))); d.add(elm.Line().down().to((xo, opb.out[1])))
    d.add(elm.Dot().at((xo, f1[1])))
    d.add(elm.Line().up(3.6).at(S1)); c6a = (S1[0], S1[1] + 3.6)
    d.add(elm.Capacitor().right().at(c6a).to((xo, c6a[1])).label('C6  4.7nF', loc='top'))
    d.add(elm.Line().down().to((xo, f1[1])))
    d.add(elm.Line().right().at(opb.out).to((xo, opb.out[1]))); d.add(elm.Dot().at((xo, opb.out[1])))
    d.add(elm.Line().right(1.0).at((xo, opb.out[1])))
    note(d, (xo + 0.1, opb.out[1] + 0.75), 'TXA', 9)
    sw = d.add(elm.Switch().right().label('U2A 74HC4066\n(pin 1)    (pin 2)', loc='top', fontsize=9))
    t = d.add(elm.Dot()); T = t.center
    note(d, (T[0] + 0.15, T[1] - 0.25), 'T', 9)
    tp(d, (T[0], T[1] - 1.2), 'TP2', ofs=(0.25, -0.15)); d.add(elm.Line(ls=':').at(T).down(1.08))
    d.add(elm.Capacitor(polar=True).right().at(T).label('C8\n10µF 16V', loc='bottom'))
    d.add(elm.Resistor().right().label('R10\n100Ω', loc='bottom'))
    d.add(elm.Line().right(0.6)); tag(d, 'right', 'LOOP_A')
    d.add(elm.Line().up(2.2).at(T)); r9t = (T[0], T[1] + 2.2)
    d.add(elm.Resistor().left().at(r9t).to((xo, r9t[1])).label('R9  100k', loc='top'))
    d.add(elm.Line().down().at((xo, r9t[1])).to((xo, opb.out[1])))
    swc = ((sw.start[0] + sw.end[0]) / 2, sw.start[1] + 0.25)
    d.add(elm.Line(ls='--').down(2.6).at(swc)); ten = (swc[0], swc[1] - 2.6)
    d.add(elm.Dot().at(ten))
    d.add(elm.Label().at((ten[0] - 0.15, ten[1] + 1.5)).label('control\npin 13', fontsize=8, color='#b22', halign='right'))
    d.add(elm.Line().left(2.2).at(ten)); tag(d, 'left', 'TX_EN')
    note(d, (ten[0] - 4.6, ten[1] - 0.45), '← GPIO33', 9)
    d.add(elm.Resistor().down().at(ten).label('R11 100k\n(parada)', loc='bottom')); d.add(elm.Ground())

    px, py = 29.5, -10.0
    d.add(elm.Label().at((px - 1.5, cy + 5.4)).label('D) ALIMENTACIÓN ANALÓGICA Y VREF', fontsize=11, halign='left'))
    tag(d, 'left', '3V3', at=(px, py), rev=True)
    note(d, (px - 3.4, py - 0.45), '← ESP32 3V3', 9)
    d.add(elm.Resistor().right().at((px, py)).label('R14\n10Ω', loc='top'))
    a3 = d.add(elm.Dot()); A3 = a3.center
    d.add(elm.Capacitor(polar=True).down().at(A3).label('C11\n47µF', loc='bottom')); d.add(elm.Ground())
    A3b = (A3[0] + 2.2, A3[1]); A3c = (A3b[0] + 2.2, A3b[1])
    d.add(elm.Line().right().at(A3).to(A3c)); d.add(elm.Dot().at(A3b)); d.add(elm.Dot().at(A3c))
    d.add(elm.Capacitor().down().at(A3b).label('C12\n100nF', loc='bottom', fontsize=9)); d.add(elm.Ground())
    d.add(elm.Line().right(1.4).at(A3c)); tag(d, 'right', '3V3A')
    d.add(elm.Resistor().down().at(A3c).label('R12\n15k', loc='bottom'))
    vr = d.add(elm.Dot()); VR = vr.center
    d.add(elm.Resistor().down().at(VR).label('R13\n10k', loc='bottom')); d.add(elm.Ground())
    VR2 = (VR[0] + 2.2, VR[1])
    d.add(elm.Line().right().at(VR).to(VR2)); d.add(elm.Dot().at(VR2))
    d.add(elm.Capacitor(polar=True).down().at(VR2).label('C9 10µF\n+ C10 100nF', loc='bottom', fontsize=9)); d.add(elm.Ground())
    d.add(elm.Line().right(1.6).at(VR2)); tag(d, 'right', 'VREF')
    note(d, (VR2[0] + 1.7, VR2[1] + 1.0), '= 1.32 V', 9)
    d.add(elm.Dot().at((VR2[0] + 0.8, VR2[1]))); d.add(elm.Line(ls=':').at((VR2[0] + 0.8, VR2[1])).up(1.1))
    tp(d, (VR2[0] + 0.8, VR2[1] + 1.22), 'TP3', ofs=(0.25, 0.1))
    d.add(elm.Line().down(2.6).at((px, py))); d.add(elm.Dot().at((px, py)))
    c13t = (px, py - 2.6)
    d.add(elm.Line().right(1.2).at(c13t)); d.add(elm.Dot().at((px + 1.2, c13t[1])))
    d.add(elm.Capacitor().down().at((px + 1.2, c13t[1])).label('C13\n100nF', loc='bottom', fontsize=9)); d.add(elm.Ground())
    d.add(elm.Line().left(0.8).at(c13t)); tag(d, 'left', '3V3 → U2-14')
    note(d, (-1.0, -20.5),
         "U1 = MCP6002 (DIP-8): pin 8 = 3V3A, pin 4 = GND.  U2 = 74HC4066 (DIP-14): pin 14 = 3V3 (con C13), pin 7 = GND.\n"
         "Switch U2A: pin 1 = TXA, pin 2 = T, pin 13 = TX_EN. Controles libres (5, 6, 12) → GND; pines 3, 4, 8, 9, 10, 11 sin conexión.\n"
         "No sustituir por CD4066 ni LM358 (no trabajan bien a 3.3 V). Alternativas a U1: MCP6022, TLV2372, OPA2340.\n"
         "Conexiones al ESP32 (zócalo U3): ADC_RX → GPIO34, DAC_TX ← GPIO25, TX_EN ← GPIO33, 3V3 y GND. Ver hoja 2.")
    note(d, (29.0, -20.5), "COMUNICADOR HART DIY v2.0 — HOJA 1 de 2: front-end HART\n"
         "ESP32 DevKit V1 + MCP6002 + 74HC4066 (módem por software)\n"
         f"Verificado por simulación: tools/afe_mna.py y hardware/sim/sim_hart_ac.py (ngspice)  |  {FECHA}")
    save(d, '../esquematico_1')

# ======================================================= HOJA 2: potencia y control
with schemdraw.Drawing(show=False) as d:
    d.config(unit=2.2, fontsize=10, lw=1.1)
    TY = 7.0
    # ---------------- E) 5 V y elevador, OR con fuente externa
    d.add(elm.Label().at((-1.0, TY)).label('E) 5 V DEL POWER BANK → ELEVADOR 24 V, Y FUENTE EXTERNA', fontsize=11, halign='left'))
    tag(d, 'left', '5V', at=(0, 4), rev=True)
    note(d, (-3.6, 3.55), '← ESP32 VIN\n(USB del power bank)', 8)
    d.add(elm.Line().right(1.2).at((0, 4))); n5 = d.add(elm.Dot()).center
    d.add(elm.Capacitor(polar=True).down().at(n5).label('C14\n100µF 16V', loc='bottom', fontsize=9)); d.add(elm.Ground())
    d.add(elm.Line().right(1.0).at(n5))
    d.add(elm.Switch().right().label('JP1 BOOST\n(puente)', loc='top', fontsize=9))
    d.add(elm.Line().right(0.6))
    m1 = d.add(elm.Ic(pins=[elm.IcPin(name='IN+', side='left', slot='2/2'), elm.IcPin(name='IN−', side='left', slot='1/2'),
                            elm.IcPin(name='OUT+', side='right', slot='2/2'), elm.IcPin(name='OUT−', side='right', slot='1/2')],
                       size=(3.4, 2.4), edgepadW=0.6).anchor('IN+').label('M1\nMT3608\najustar a 24.0 V', loc='center', fontsize=9))
    d.add(elm.Line().left(0.5).at(m1['IN−'])); d.add(elm.Ground())
    d.add(elm.Line().right(0.5).at(m1['OUT−'])); d.add(elm.Ground())
    d.add(elm.Line().right(0.8).at(m1['OUT+']))
    d.add(elm.Diode().right().label('D7\n1N5819', loc='top', fontsize=9))
    vs = d.add(elm.Dot()).center
    d.add(elm.Line().right(1.2).at(vs)); vs2 = d.add(elm.Dot()).center
    d.add(elm.Capacitor(polar=True).down().at(vs2).label('C16\n47µF 50V', loc='bottom', fontsize=9)); d.add(elm.Ground())
    d.add(elm.Line().right(1.4).at(vs2)); tag(d, 'right', 'VSUP 24V')
    tp(d, (vs2[0] + 0.7, vs2[1]), 'TP6', ofs=(-0.3, 0.35)); d.add(elm.Dot().at((vs2[0] + 0.7, vs2[1])))
    d.add(elm.Dot(open=True).at((vs[0] - 3.0, vs[1] - 4.0)).label('FUENTE EXT +\nJ3-1 (24 V; 20–30 V)', loc='left', fontsize=9))
    d.add(elm.Diode().right().at((vs[0] - 3.0, vs[1] - 4.0)).to((vs[0], vs[1] - 4.0)).label('D8 1N4007', loc='bottom', fontsize=9))
    d.add(elm.Line().up().to(vs))
    d.add(elm.Dot(open=True).at((vs[0] - 3.0, vs[1] - 5.6)).label('COM (−)\nJ3-2', loc='left', fontsize=9))
    d.add(elm.Line().right(0.8).at((vs[0] - 3.0, vs[1] - 5.6))); d.add(elm.Ground())
    note(d, (-1.0, -3.6), 'El OR de diodos (D7/D8) deja pasar la fuente más alta.\n'
         'Sin JP1 el elevador queda apagado (solo fuente externa).\n'
         'J3-2 (COM) es la tierra de la placa: también sirve para\n'
         'transmisores de 4 hilos con salida activa (ver JP2).', 8)

    # ---------------- F) filtro + limitador
    fx, fy = 26.0, 4.0
    d.add(elm.Label().at((fx - 1.0, TY)).label('F) FILTRO (multiplicador de capacitancia) + LIMITADOR ~30 mA', fontsize=11, halign='left'))
    tag(d, 'left', 'VSUP 24V', at=(fx, fy), rev=True)
    d.add(elm.Line().right(0.8).at((fx, fy))); top = d.add(elm.Dot()).center
    d.add(elm.Resistor().down(2.6).at(top).label('R15\n2.2k', loc='bottom', fontsize=9))
    qf = d.add(elm.Dot()).center
    d.add(elm.Capacitor(polar=True).left(2.4).at(qf).label('C17\n47µF 50V', loc='bottom', fontsize=9))
    d.add(elm.Ground())
    d.add(elm.Resistor().right(2.6).at(qf).label('R16\n1k', loc='bottom', fontsize=9))
    qb = d.add(elm.Dot()).center
    q1 = d.add(elm.BjtNpn(circle=True).right().anchor('base').at((qb[0] + 0.6, qb[1])).label('Q1\nTIP31C', loc='right', fontsize=9))
    d.add(elm.Line().right(0.6).at(qb))
    d.add(elm.Line().up().at(q1.collector).to((q1.collector[0], top[1])))
    d.add(elm.Line().left().to(top))
    d.add(elm.Line().down(0.6).at(q1.emitter)); em = d.add(elm.Dot()).center
    d.add(elm.Resistor().down(2.6).at(em).label('R17\n22Ω', loc='right', fontsize=9))
    vl = d.add(elm.Dot()).center
    q2 = d.add(elm.BjtNpn(circle=True).left().anchor('base').at((em[0] - 1.1, (em[1] + vl[1]) / 2)).flip().label('Q2\nBC547', loc='left', fontsize=9))
    d.add(elm.Line().right().at(q2.base).to((em[0], q2.base[1])))
    d.add(elm.Line().up().at((em[0], q2.base[1])).to(em))
    d.add(elm.Line().up().at(q2.collector).to((q2.collector[0], qb[1]))); d.add(elm.Line().right().to(qb))
    d.add(elm.Line().down().at(q2.emitter).to((q2.emitter[0], vl[1]))); d.add(elm.Line().right().to(vl))
    d.add(elm.Diode().right().at(vl).label('D5\n1N4148', loc='bottom', fontsize=9))
    d.add(elm.Line().right(0.6)); tag(d, 'right', 'VOUT')
    note(d, (fx - 1.0, fy - 8.6), 'R15·C17 filtra el rizo del elevador (−56 dB a 1.2 kHz, simulado).\n'
         'Q2 roba la base de Q1 cuando la caída en R17 llega a ~0.65 V:\n'
         'corto en bornes = ~31 mA y 0.4–0.9 W en Q1 (sin disipador).\n'
         'D5 impide que un voltaje externo entre a Q1.', 8)

    # ---------------- G) relevador de modo + carga HART
    gx, gy = 0.0, -16.0
    d.add(elm.Label().at((gx - 1.0, gy + 4.2)).label('G) RELEVADOR DE MODO K1 + CARGA HART (reposo = LAZO, energizado = ALIMENTAR)', fontsize=11, halign='left'))
    tag(d, 'left', 'VOUT', at=(gx, gy), rev=True)
    d.add(elm.Line().right(0.6).at((gx, gy)))
    d.add(elm.Switch(action=None).right().label('K1 polo 1\nCOM 4 → NA 8', loc='top', fontsize=9))
    lps = d.add(elm.Dot().label('LPS', loc='bottom', fontsize=8)).center
    d.add(elm.Resistor().right().label('R22 240Ω ½W 1%', loc='top', fontsize=9))
    d.add(elm.Line().right(0.6)); xp = d.add(elm.Dot(open=True).label('LAZO+ (J1-1)', loc='right', fontsize=9)).center
    tag(d, 'left', 'SHT', at=(gx, gy - 3.2), rev=True)
    d.add(elm.Line().right(0.6).at((gx, gy - 3.2)))
    d.add(elm.Switch(action=None).right().label('K1 polo 2\nCOM 13 → NA 9', loc='top', fontsize=9))
    d.add(elm.Line().right().to((xp[0], gy - 3.2))); d.add(elm.Dot(open=True).label('LAZO− (J1-2)', loc='right', fontsize=9))
    d.add(elm.Line(ls='--').at((gx + 1.8, gy - 0.35)).down(1.5))
    jy = gy - 5.4
    tag(d, 'left', 'LPS', at=(gx, jy), rev=True)
    d.add(elm.Line().right(0.6).at((gx, jy)))
    d.add(elm.Switch().right().label('JP2 "4 HILOS"', loc='top', fontsize=9))
    d.add(elm.Line().right(0.6)); tag(d, 'right', 'SHT')
    note(d, (gx - 1.0, jy - 0.8), 'JP2 normalmente QUITADO. Solo para transmisor de 4 hilos con salida activa:\n'
         'mA+ → LAZO+, mA− → COM (J3-2), K1 en reposo.', 8)
    # bobina y su manejador
    bx2, by2 = gx + 16.6, gy + 1.6
    tag(d, 'left', '5V', at=(bx2, by2), rev=True)
    d.add(elm.Line().right(0.8).at((bx2, by2))); c5 = d.add(elm.Dot()).center
    d.add(elm.Inductor2(loops=3).down(2.6).at(c5).label('K1\nbobina\n1–16', loc='right', fontsize=9))
    rlc = d.add(elm.Dot()).center
    xd = c5[0] + 1.8
    d.add(elm.Line().right().at(c5).to((xd, c5[1]))); d.add(elm.Dot().at((xd, c5[1])))
    d.add(elm.Diode().up(2.6).at((xd, rlc[1])).label('D6\n1N4148', loc='right', fontsize=9))
    d.add(elm.Line().right().at(rlc).to((xd, rlc[1]))); d.add(elm.Dot().at((xd, rlc[1])))
    xl = xd + 2.6
    d.add(elm.Line().right().at((xd, c5[1])).to((xl, c5[1])))
    d.add(elm.Resistor().down(1.3).label('R20 1k', loc='right', fontsize=9))
    d.add(elm.LED().down(1.3).label('LED1', loc='left', fontsize=8))
    note(d, (xl + 0.9, c5[1] - 1.1), 'LED1 rojo:\n"24 V EN\nBORNES"', 8)
    d.add(elm.Line().left().to((xd, rlc[1])))
    d.add(elm.Line().down(1.6).at(rlc))
    q3 = d.add(elm.BjtNpn(circle=True).right().anchor('collector').label('Q3\n2N2222A', loc='right', fontsize=9))
    d.add(elm.Ground().at(q3.emitter))
    d.add(elm.Line().left(1.6).at(q3.base)); qdb = d.add(elm.Dot()).center
    d.add(elm.Resistor().down(2.0).at(qdb).label('R19 10k', loc='bottom', fontsize=9)); d.add(elm.Ground())
    d.add(elm.Switch().left(2.2).at(qdb).label('SW1-2\nARMAR 24V', loc='top', fontsize=9))
    d.add(elm.Resistor().left(2.2).label('R18 1k', loc='top', fontsize=9))
    tag(d, 'left', 'GPIO19')
    note(d, (gx - 1.0, gy - 8.2), 'Sin energía (o con SW1-2 apagado) el relevador queda en reposo:\n'
         'los bornes solo ven el acoplamiento HART (capacitores) y los divisores de 4.7 MΩ.\n'
         'El firmware cierra K1 solo si NO hay voltaje en bornes (enclavamiento).\n'
         'R22 va del lado LAZO+ y el shunt del lado LAZO−: así el receptor HART ve\n'
         'la señal completa también cuando la placa alimenta (simulado: 290 Ω, 750 mVpp en el ADC).', 8)

    # ---------------- H) resistencia HART + medición
    hx, hy = 26.0, -13.0
    d.add(elm.Label().at((hx - 1.0, gy + 4.2)).label('H) SHUNT + MEDICIÓN (ADS1115, 16 bits)', fontsize=11, halign='left'))
    tag(d, 'left', 'SHT', at=(hx, hy), rev=True)
    d.add(elm.Line().right(1.2).at((hx, hy)))
    sht = d.add(elm.Dot()).center
    d.add(elm.Resistor().right().label('R23 10Ω 1%\n(shunt)', loc='top', fontsize=9))
    shg = d.add(elm.Dot()).center
    d.add(elm.Line().right(0.6)); d.add(elm.Switch().right(1.4).label('W1', loc='top', fontsize=8)); d.add(elm.Ground())
    d.add(elm.Resistor().down(2.6).at(sht).label('R24\n1k', loc='left', fontsize=9)); a0 = d.add(elm.Dot()).center
    d.add(elm.Resistor().down(2.6).at(shg).label('R25\n1k', loc='right', fontsize=9)); a1 = d.add(elm.Dot()).center
    d.add(elm.Line().down(1.0).at(a0)); a0b = d.add(elm.Dot()).center
    d.add(elm.Line().down(1.0).at(a1)); a1b = d.add(elm.Dot()).center
    d.add(elm.Capacitor().right().at(a0b).to(a1b).label('C18 100nF', loc='bottom', fontsize=8))
    d.add(elm.Line().left(1.0).at(a0b)); tag(d, 'left', 'AIN0')
    d.add(elm.Line().right(1.0).at(a1b)); tag(d, 'right', 'AIN1')
    for k, (net, rr, rp, cc, ain) in enumerate((('LAZO+', 'R26', 'R27', 'C19', 'AIN3'), ('LAZO−', 'R28', 'R29', 'C20', 'AIN2'))):
        y0 = hy - 8.0 - 3.6 * k
        d.add(elm.Dot(open=True).at((hx, y0)).label(net, loc='left', fontsize=9))
        d.add(elm.Resistor().right().at((hx, y0)).label(f'{rr} 4.7M', loc='top', fontsize=9))
        n = d.add(elm.Dot()).center
        d.add(elm.Resistor().down(1.8).at(n).label(f'{rp} 100k', loc='left', fontsize=8)); d.add(elm.Ground())
        d.add(elm.Line().right(1.6).at(n)); m = d.add(elm.Dot()).center
        d.add(elm.Capacitor().down(1.8).at(m).label(f'{cc} 100nF', loc='right', fontsize=8)); d.add(elm.Ground())
        d.add(elm.Line().right(1.4).at(m)); tag(d, 'right', ain)
    ux, uy = hx + 16.5, hy - 9.0
    u4 = d.add(elm.Ic(pins=[elm.IcPin(name='ADDR', side='left'), elm.IcPin(name='SDA', side='left'), elm.IcPin(name='SCL', side='left'),
                            elm.IcPin(name='GND', side='left'), elm.IcPin(name='VDD', side='left'),
                            elm.IcPin(name='A3', side='right'), elm.IcPin(name='A2', side='right'), elm.IcPin(name='A1', side='right'),
                            elm.IcPin(name='A0', side='right'), elm.IcPin(name='ALRT', side='right')],
                       size=(2.6, 5.4), pinspacing=1.0).at((ux, uy)).label('U4  módulo ADS1115\n(dirección 0x48)', loc='top', fontsize=9))
    for pn, tx in (('VDD', '3V3'), ('GND', 'GND'), ('SCL', 'GPIO22'), ('SDA', 'GPIO21'), ('ADDR', 'GND')):
        d.add(elm.Line().left(0.8).at(u4[pn])); tag(d, 'left', tx)
    for pn, tx in (('A0', 'AIN0'), ('A1', 'AIN1'), ('A2', 'AIN2'), ('A3', 'AIN3')):
        d.add(elm.Line().right(0.8).at(u4[pn])); tag(d, 'right', tx)
    note(d, (u4['ALRT'][0] + 0.3, u4['ALRT'][1] + 0.35), '(sin conexión)', 8)
    note(d, (hx - 1.0, hy - 17.2), 'mA = (AIN0 − AIN1) / 10 Ω        V en bornes = −(AIN2 − AIN3) × 48\n'
         'W1 une el shunt a tierra en un solo punto (medición Kelvin).\n'
         'La carga HART de 250 Ω = R22 (240 Ω, lado LAZO+) + R23 (shunt 10 Ω, lado LAZO−).\n'
         'JP2 (4 hilos): mA+ → LAZO+, mA− → COM (J3-2).', 8)

    # ---------------- I) ESP32
    note(d, (-1.0, -35.0),
         "I) ESP32 DevKit V1 (30 pines) en zócalo U3 — asignación de pines v2\n"
         "  GPIO34 ← ADC_RX     GPIO25 → DAC_TX     GPIO33 → TX_EN      GPIO22 ↔ SCL     GPIO21 ↔ SDA\n"
         "  GPIO19 → RELE (R18, SW1-2, Q3)          GPIO18 ← ESCRITURA (SW1-1 a GND, R21 10k a 3V3)\n"
         "  VIN = 5V (entrada del power bank por el USB del ESP32)    3V3 → front-end y ADS1115    GND común\n"
         "  Interruptor DIP SW1:  1 = ESCRITURA HART (ON = permite escribir)   2 = ARMAR 24V (ON = el relevador puede cerrar)", 9)
    note(d, (26.0, -35.0), "COMUNICADOR HART DIY v2.0 — HOJA 2 de 2\n"
         "Alimentación de lazo 24 V, relevador de modo, medición de mA/V\n"
         f"Etapa de 24 V verificada con ngspice: hardware/sim  |  {FECHA}")
    save(d, '../esquematico_2')
print('ok')

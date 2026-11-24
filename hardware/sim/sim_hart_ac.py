"""
sim_hart_ac.py — Simulación AC (ngspice) de la ruta HART completa: front-end
(acoplamiento C1/C2, receptor U1A, salida del transmisor) + etapa de 24 V + carga de
250 Ω, en los modos de conexión de la placa.

Para cada modo reporta, a 1200 y 2200 Hz:
  Z lazo : impedancia que ve el transmisor (= mVpp en sus bornes por cada 1 mApp HART)
  RX ADC : mVpp en el ADC del ESP32 por cada 1 mApp que modula el transmisor
  TX     : mVpp en los bornes del transmisor por cada 1 Vpp a la salida de U1B (TXA)

  python sim_hart_ac.py [anterior]   (requiere ngspice; "anterior" = topología previa
                                      con los 250 Ω del lado de LAZO−, para comparar)
"""
import subprocess, tempfile, os, re, sys

AQUI = os.path.dirname(os.path.abspath(__file__))

AFE = """
* Front-end HART (pequeña señal). G = tierra de la placa.
.subckt AFE LP LN G ADC TXA TXON rsw=1e9
R1  LP P1 100
C1  P1 LA 2.2u
R2  LN N1 100
C2  N1 G  2.2u
R3  LA G  47k
* receptor: pasa-banda inversor con op-amp ideal (VREF = tierra de AC)
C3  LA RI 10n
R4  RI INV 33k
R5  INV OUTA 100k
C4  INV OUTA 390p
EOA OUTA G G INV 1e6
R6  OUTA ADC 1k
C5  ADC G 10n
* transmisor: TXA -> switch 74HC4066 (Ron ~150 ohm cerrado, abierto 1 Gohm) -> T -> C8 -> R10 -> LA
RSW TXA T {rsw}
R9  T  TXA 100k
C8  T  TC 10u
R10 TC LA 100
.ends
"""

ETAPA = """
* Etapa de 24 V (ver etapa.inc)
VB   VB   0 DC 24
D7   VB   VSUP D1N5819
C16  VSUP 0    47u
R15  VSUP QF   2.2k
C17  QF   0    47u
R16  QF   QB   1k
Q1   VSUP QB EM TIP31C_TIP
R17  EM   VLIM 22
Q2   QB   EM VLIM BC547B
D5   VLIM VOUT D1N4148
"""

def carga(modo, anterior):
    """Relevador, carga de 250 ohm y divisores según el modo."""
    div = "R26 LP A3 4.7Meg\nR27 A3 {g} 100k\nR28 LN A2 4.7Meg\nR29 A2 {g} 100k\n"
    if modo == 'ALIMENTAR':
        if anterior:     # 250 ohm del lado de LAZO-
            return ("RK1A VOUT LP 0.1\nRK1B LN RL 0.1\nR22 RL SHT 240\nR23 SHT 0 10\n"
                    + div.format(g='0'))
        return open(os.path.join(AQUI, 'etapa.inc')).read().split('* divisores')[0].split('D5   VLIM VOUT D1N4148')[1] \
            + div.format(g='0')
    if modo == 'CUATRO_HILOS':   # K1 abierto, JP2 puesto, mA- a COM (tierra de la placa)
        if anterior:
            return "RJP2 LN RL 0.1\nR22 RL SHT 240\nR23 SHT 0 10\n" + div.format(g='0')
        return "R22 LPS LP 240\nRJP2 LPS SHT 0.1\nR23 SHT 0 10\n" + div.format(g='0')
    raise ValueError(modo)

def corre(net, control):
    txt = f"* hart ac\n.include {AQUI}/modelos.lib\n{AFE}\n{net}\n.control\nset noaskquit\n{control}\n.endc\n.end\n"
    with tempfile.NamedTemporaryFile('w', suffix='.cir', delete=False) as f:
        f.write(txt); nombre = f.name
    r = subprocess.run(['ngspice', '-b', nombre], capture_output=True, text=True, timeout=120)
    os.unlink(nombre)
    return r.stdout + r.stderr

def meas(out, k):
    m = re.findall(k + r'\s*=\s*([-+0-9.eE]+)', out)
    if not m:
        raise RuntimeError('sin medición ' + k + '\n' + out[-1500:])
    return float(m[0])

CTRL = """ac lin 141 1000 2400
let z=mag(v(lp)-v(ln))
let a={a}
meas ac z1 find z at=1200
meas ac z2 find z at=2200
meas ac a1 find a at=1200
meas ac a2 find a at=2200
"""

def circuito(modo, anterior, tx):
    """tx=False: el transmisor modula 1 A (=> V = ohm). tx=True: TXA = 1 V de AC."""
    ac_rx = '0' if tx else '1'
    vtx = "VTX TXA {g} DC 0 AC 1\nVON TXON {g} DC 1\n" if tx else "VTX TXA {g} DC 0\nVON TXON {g} DC 0\n"
    rsw = ' rsw=150' if tx else ''
    if modo == 'LAZO':
        # lazo vivo: fuente del DCS 24 V + 250 ohm en el negativo; placa flotante (tierra GB)
        # conectada en los bornes del transmisor. GB queda definida en DC por los divisores.
        net = ("VDCS VD 0 DC 24\nRDCS LN 0 250\n"
               f"ITX LP LN DC 12m AC {ac_rx}\nRXL VD LP 0.1\n"
               "R26 LP A3 4.7Meg\nR27 A3 GB 100k\nR28 LN A2 4.7Meg\nR29 A2 GB 100k\n"
               "XAFE LP LN GB ADC TXA TXON AFE" + rsw + "\n" + vtx.format(g='GB'))
        return net, 'GB'
    if modo == 'CUATRO_HILOS':
        net = (f"ITX 0 LP DC 12m AC {ac_rx}\n" + carga(modo, anterior)
               + "XAFE LP LN 0 ADC TXA TXON AFE" + rsw + "\n" + vtx.format(g='0'))
        return net, '0'
    net = (ETAPA + f"ITX LP LN DC 12m AC {ac_rx}\n" + carga(modo, anterior)
           + "XAFE LP LN 0 ADC TXA TXON AFE" + rsw + "\n" + vtx.format(g='0'))
    return net, '0'

def evalua(modo, anterior=False):
    net, g = circuito(modo, anterior, tx=False)
    out = corre(net, CTRL.format(a='mag(v(adc))' if g == '0' else f'mag(v(adc)-v({g}))'))
    z1, z2, a1, a2 = (meas(out, k) for k in ('z1', 'z2', 'a1', 'a2'))
    net, g = circuito(modo, anterior, tx=True)
    out = corre(net, CTRL.format(a='mag(v(adc))' if g == '0' else f'mag(v(adc)-v({g}))'))
    t1, t2 = meas(out, 'z1'), meas(out, 'z2')
    # 1 A de AC => V (ohm) ; 1 mApp => mVpp numéricamente igual a ohm
    return dict(z=(z1, z2), rx=(a1, a2), tx=(t1 * 1000, t2 * 1000))

if __name__ == '__main__':
    anterior = len(sys.argv) > 1 and sys.argv[1] == 'anterior'
    print('== Ruta HART completa (AC):', 'TOPOLOGIA ANTERIOR' if anterior else 'topologia v2 final')
    print('   modo          | Z lazo 1k2/2k2 (ohm) | RX en ADC por 1 mApp | TX en bornes por 1 Vpp en TXA')
    for modo in ('LAZO', 'ALIMENTAR', 'CUATRO_HILOS'):
        r = evalua(modo, anterior)
        print(f"   {modo:13s} | {r['z'][0]:6.0f} / {r['z'][1]:6.0f}      |"
              f" {r['rx'][0]:5.0f} / {r['rx'][1]:5.0f} mVpp   | {r['tx'][0]:5.0f} / {r['tx'][1]:5.0f} mVpp")
    print('   Norma HART: carga del lazo 230..1100 ohm; detectar >= 120 mVpp; con TX ~1.2 Vpp en TXA')

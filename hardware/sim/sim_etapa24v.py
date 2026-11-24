"""
sim_etapa24v.py — Simulación (ngspice) de la etapa de alimentación del lazo:
puntos de operación, límite de corriente en corto, rechazo del rizo del elevador
e impedancia del lazo vista por el transmisor en la banda HART.
  python sim_etapa24v.py        (requiere ngspice en el PATH)
"""
import subprocess, tempfile, os, re, math

AQUI = os.path.dirname(os.path.abspath(__file__))

def corre(cuerpo, control, qmodel='TIP31C_TIP'):
    net = f"""* etapa 24V
.include {AQUI}/modelos.lib
.param dummy=0
{open(os.path.join(AQUI, 'etapa.inc')).read().replace('QMODEL', qmodel)}
{cuerpo}
.control
set noaskquit
{control}
.endc
.end
"""
    with tempfile.NamedTemporaryFile('w', suffix='.cir', delete=False) as f:
        f.write(net); nombre = f.name
    r = subprocess.run(['ngspice', '-b', nombre], capture_output=True, text=True, timeout=120)
    os.unlink(nombre)
    return r.stdout + r.stderr

def valores(salida, clave):
    return [float(x) for x in re.findall(clave + r'\s*=\s*([-+0-9.eE]+)', salida)]

def dc_barrido(vb=24.0, qmodel='TIP31C_TIP'):
    filas = []
    for ima in (3.6, 4.0, 12.0, 20.0, 21.0, 22.5):
        out = corre(f"VB VB 0 DC {vb}\nITX LP LN DC {ima}m",
                    "op\nprint v(lp)-v(ln) v(vsup)-v(em) v(sht)/10 v(em)-v(vlim) v(a3)-v(a2)", qmodel)
        vals = re.findall(r'=\s*([-+0-9.eE]+)', out)
        vt, vce, i, vrs, vads = [float(v) for v in vals[-5:]]
        filas.append((ima, vt, vce, i * 1000, vce * ima / 1000, vads))
    return filas

def corto(destino, vb=24.0, qmodel='TIP31C_TIP'):
    carga = {'bornes': "RSC LP LN 0.1", 'tierra': "RSC LP 0 0.1",
             'jp2': "RSC LPS SHT 0.1"}[destino]   # jp2 = JP2 puesto por error con K1 cerrado
    out = corre(f"VB VB 0 DC {vb}\n{carga}",
                "op\nprint (v(em)-v(vlim))/22 v(vsup)-v(em) v(qb)-v(vlim) v(qf)", qmodel)
    vals = [float(v) for v in re.findall(r'=\s*([-+0-9.eE]+)', out)[-4:]]
    i, vce, vqb, vqf = vals
    return i * 1000, vce, vce * i

def rizo():
    out = corre("VB VB 0 DC 24 AC 1\nITX LP LN DC 12m",
                "ac dec 20 10 3e6\nlet r=db(v(lp)-v(ln))\n" + "\n".join(
                    f"meas ac g{n} find r at={f}" for n, f in
                    (('100', 100), ('1k2', 1200), ('2k2', 2200), ('10k', 1e4), ('100k', 1e5), ('1m2', 1.2e6))))
    return {k: valores(out, 'g' + k)[0] for k in ('100', '1k2', '2k2', '10k', '100k', '1m2')}

def impedancia_lazo():
    out = corre("VB VB 0 DC 24\nITX LP LN DC 12m AC 1",
                "ac dec 50 100 1e4\nlet z=mag(v(lp)-v(ln))\nmeas ac z1 find z at=1200\nmeas ac z2 find z at=2200")
    return valores(out, 'z1')[0], valores(out, 'z2')[0]

def transitorio_corto():
    cuerpo = """VB VB 0 DC 24
ITX LP LN DC 12m
VCTL CTL 0 PULSE(0 1 50m 1u 1u 1 2)
SCORTO LP 0 CTL 0 SWM
.model SWM SW(VT=0.5 VH=0.1 RON=0.1 ROFF=1e9)
"""
    out = corre(cuerpo, "tran 5u 80m\nlet iq=(v(em)-v(vlim))/22\n"
                "meas tran ipico max iq from=50m to=55m\n"
                "meas tran ia find iq at=51m\nmeas tran ib find iq at=70m")
    return [valores(out, k)[0] * 1000 for k in ('ipico', 'ia', 'ib')]

if __name__ == '__main__':
    print('== Punto de operacion (elevador 24.0 V; Q1 beta 60 y beta 20 = peor caso)')
    print('   I tx   |  V bornes  | Vce Q1 | P Q1   | I shunt | V ADS (AIN3-AIN2)')
    for q in ('TIP31C_TIP', 'TIP31C_BAJO'):
        for (ima, vt, vce, ish, p, vads) in dc_barrido(qmodel=q):
            print(f'  {ima:5.1f} mA | {vt:6.2f} V  | {vce:5.2f} V | {p*1000:4.0f} mW | {ish:6.3f} mA | {vads*1000:6.1f} mV   [{q}]')
    print('\n== Corto circuito (limitador)')
    for d in ('bornes', 'tierra', 'jp2'):
        for vb, txt in ((24.0, 'elevador 24 V'), (29.3, 'fuente externa 30 V')):
            i, vce, p = corto(d, vb)
            nombre = {'bornes': 'LAZO+ a LAZO-', 'tierra': 'LAZO+ a COM', 'jp2': 'JP2 puesto + K1'}[d]
            print(f'  corto {nombre:15s} con {txt:20s}: I = {i:5.1f} mA, Vce = {vce:5.2f} V, P(Q1) = {p:4.2f} W')
    print('\n== Rechazo del rizo del elevador hasta los bornes (dB)')
    for k, v in rizo().items():
        print(f'  {k:>5s} Hz: {v:7.1f} dB')
    z1, z2 = impedancia_lazo()
    print(f'\n== Impedancia del lazo vista por el transmisor: {z1:.0f} ohm a 1200 Hz, {z2:.0f} ohm a 2200 Hz')
    print(f'   -> senal HART del transmisor (1 mA pp): {z1:.0f}..{z2:.0f} mVpp (norma: 120 mVpp minimo detectable)')
    ip, i1, i20 = transitorio_corto()
    print(f'\n== Corto repentino a tierra con 12 mA circulando: pico {ip:.0f} mA, a 1 ms {i1:.1f} mA, a 20 ms {i20:.1f} mA')

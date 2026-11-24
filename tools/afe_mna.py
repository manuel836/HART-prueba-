"""
Análisis AC (MNA) del front-end analógico HART DIY.
Modelo lineal: R, C, fuentes ideales de V e I, op-amp ideal (nulor),
switch = resistencia Ron (cerrado) o abierto.
"""
import numpy as np

class Circuit:
    def __init__(self):
        self.nodes = {'0': 0}
        self.el = []
    def n(self, name):
        if name not in self.nodes:
            self.nodes[name] = len(self.nodes)
        return self.nodes[name]
    def R(self, a, b, val): self.el.append(('Y', self.n(a), self.n(b), lambda w, v=val: 1.0/v))
    def C(self, a, b, val): self.el.append(('Y', self.n(a), self.n(b), lambda w, v=val: 1j*w*v))
    def V(self, a, b, val, name): self.el.append(('V', self.n(a), self.n(b), val, name))
    def I(self, a, b, val): self.el.append(('I', self.n(a), self.n(b), val))  # corriente de a hacia b por fuera (inyecta en b)
    def OPAMP(self, inp, inn, out): self.el.append(('OA', self.n(inp), self.n(inn), self.n(out)))
    def solve(self, f):
        w = 2*np.pi*f
        N = len(self.nodes) - 1
        vs = [e for e in self.el if e[0] in ('V', 'OA')]
        M = N + len(vs)
        A = np.zeros((M, M), complex); z = np.zeros(M, complex)
        k = N
        for e in self.el:
            if e[0] == 'Y':
                _, a, b, y = e; y = y(w)
                for (i, j, s) in ((a, a, 1), (b, b, 1), (a, b, -1), (b, a, -1)):
                    if i and j: A[i-1, j-1] += s*y
            elif e[0] == 'I':
                _, a, b, val = e
                if a: z[a-1] -= val
                if b: z[b-1] += val
            elif e[0] == 'V':
                _, a, b, val, _n = e
                if a: A[a-1, k] += 1; A[k, a-1] += 1
                if b: A[b-1, k] -= 1; A[k, b-1] -= 1
                z[k] = val; k += 1
            elif e[0] == 'OA':
                _, p, m, o = e
                # la salida suministra la corriente necesaria; restricción v+ - v- = 0
                if o: A[o-1, k] += 1
                if p: A[k, p-1] += 1
                if m: A[k, m-1] -= 1
                k += 1
        x = np.linalg.solve(A, z)
        v = {name: (x[i-1] if i else 0) for name, i in self.nodes.items()}
        return v

# ---------------- valores del diseño ----------------
P = dict(
    R1=100, R2=100, C1=2.2e-6, C2=2.2e-6,          # acoplamiento al lazo (DC aislado en ambas patas)
    Rlb=47e3,                                       # polarización de LOOP_A a GND
    Cin=10e-9, Rin=33e3, Rf=100e3, Cf=390e-12,      # RX pasa-banda inversor (ganancia ~3)
    Raa=1e3, Caa=10e-9,                             # antialias hacia ADC
    Rs1=10e3, Rs2=10e3, Cs1=4.7e-9, Cs2=2.2e-9,     # Sallen-Key LPF del DAC
    Ron=100, Rtb=100e3, Ctx=10e-6, Rtx=100,         # switch 74HC4066 (Ron ~100 ohm a 3.3 V), bias nodo T, acoplo TX
)

def build(p, sw_on, loop_R=250.0, slave_I=0.0, dac_V=0.0, loop_V=None):
    c = Circuit()
    # Lazo: resistencia de carga entre HP y HN (la fuente de 24 V es corto en AC)
    if loop_R is not None:
        c.R('HP', 'HN', loop_R)
    if slave_I:
        c.I('HN', 'HP', slave_I)   # transmisor = fuente de corriente AC
    if loop_V is not None:
        c.V('HP', 'HN', loop_V, 'VL')
    # Si nada referencia HN a tierra, el circuito flota: anclamos HN con R enorme (no afecta)
    c.R('HN', '0', 1e12)
    # Acoplamiento
    c.R('HP', 'P1', p['R1']); c.C('P1', 'LA', p['C1'])
    c.R('HN', 'N1', p['R2']); c.C('N1', '0', p['C2'])
    c.R('LA', '0', p['Rlb'])
    # RX
    c.C('LA', 'RI', p['Cin']); c.R('RI', 'INV', p['Rin'])
    c.R('INV', 'OUTA', p['Rf']); c.C('INV', 'OUTA', p['Cf'])
    c.OPAMP('VREF', 'INV', 'OUTA')
    c.V('VREF', '0', 0.0, 'VREF')   # VREF es tierra en AC
    c.R('OUTA', 'ADC', p['Raa']); c.C('ADC', '0', p['Caa'])
    # TX
    c.V('DAC', '0', dac_V, 'VDAC')
    c.R('DAC', 'S1', p['Rs1']); c.R('S1', 'S2', p['Rs2'])
    c.C('S1', 'OUTB', p['Cs1']); c.C('S2', '0', p['Cs2'])
    c.OPAMP('S2', 'OUTB', 'OUTB')
    if sw_on:
        c.R('OUTB', 'T', p['Ron'])
    else:
        c.R('OUTB', 'T', 1e12)
    c.R('T', 'OUTB', p['Rtb'])   # R9: de T a TXA (salida de U1B), en paralelo con el switch
    c.C('T', 'TC', p['Ctx']); c.R('TC', 'LA', p['Rtx'])
    return c

def db(x): return 20*np.log10(abs(x))

if __name__ == '__main__':
    p = P
    print("=== RX: lazo 250 ohm, transmisor esclavo 1 mA p-p (0.5 mA pico) ===")
    for f in (50, 60, 300, 600, 1200, 1700, 2200, 4000, 8000, 16000, 19200, 36200):
        v = build(p, sw_on=False, slave_I=0.5e-3).solve(f)
        vl = v['HP'] - v['HN']
        print(f"f={f:6d} Hz  V_lazo={abs(vl)*1e3*2:7.1f} mVpp   V_ADC={abs(v['ADC'])*1e3*2:7.1f} mVpp   ganancia ADC/lazo={abs(v['ADC']/vl):5.2f} ({db(v['ADC']/vl):+5.1f} dB)")
    # Carga en reposo: comparar con lazo sin dispositivo
    print("\n=== Carga sobre el lazo en reposo (TX apagado) ===")
    for f in (1200, 2200):
        v = build(p, sw_on=False, slave_I=0.5e-3).solve(f)
        vl = abs(v['HP'] - v['HN'])
        vref = 0.5e-3*250
        print(f"f={f} Hz: señal del esclavo con dispositivo {vl*2e3:.1f} mVpp vs sin dispositivo {vref*2e3:.1f} mVpp  -> atenuación {100*(1-vl/vref):.2f} %")
        # impedancia de entrada vista desde el lazo
        c = build(p, sw_on=False, loop_R=None, loop_V=1.0)
        vv = c.solve(f)
    # Impedancia de entrada: inyectar 1 V y medir corriente via R1
    for f in (60, 1200, 2200):
        c = build(p, sw_on=False, loop_R=None, loop_V=1.0); v = c.solve(f)
        i = (v['HP'] - v['P1'])/p['R1']
        print(f"Zin(TX apagado) @ {f} Hz = {abs(1/i)/1e3:8.1f} kohm")
    for f in (1200, 2200):
        c = build(p, sw_on=True, loop_R=None, loop_V=1.0, dac_V=0.0); v = c.solve(f)
        i = (v['HP'] - v['P1'])/p['R1']
        print(f"Zin(TX encendido, DAC quieto) @ {f} Hz = {abs(1/i):8.1f} ohm")

    print("\n=== TX: DAC 1 Vpp -> voltaje en el lazo ===")
    for RL in (250, 500, 600):
        out = []
        for f in (1200, 2200):
            v = build(p, sw_on=True, loop_R=RL, dac_V=1.0).solve(f)
            vl = v['HP'] - v['HN']
            out.append((f, abs(vl), abs(v['LA']), abs(v['OUTB']), abs(v['ADC'])))
        s = "  ".join(f"{f} Hz: lazo={a*1e3:6.1f} mVpp/Vpp, LA={la*1e3:6.1f}, eco_ADC={adc*1e3:6.0f} mVpp/Vpp" for f, a, la, ob, adc in out)
        print(f"R_lazo={RL}: {s}")
    v12 = abs((lambda v: v['HP']-v['HN'])(build(p, True, 250, dac_V=1.0).solve(1200)))
    v22 = abs((lambda v: v['HP']-v['HN'])(build(p, True, 250, dac_V=1.0).solve(2200)))
    target = 0.5
    print(f"\nPara {target*1e3:.0f} mVpp en 250 ohm: DAC = {target/v12:.3f} Vpp @1200, {target/v22:.3f} Vpp @2200 (promedio {target/((v12+v22)/2):.3f} Vpp)")
    dac_vpp = target/((v12+v22)/2)
    print(f"  -> amplitud en cuentas DAC (8 bit, 3.3 V): pico = {dac_vpp/2/3.3*255:.1f} cuentas")
    print(f"  -> con 500 ohm de lazo resultan {dac_vpp*abs((lambda v: v['HP']-v['HN'])(build(p, True, 500, dac_V=1.0).solve(1700)))*1e3:.0f} mVpp")
    # Eco propio en ADC durante TX
    v = build(p, True, 250, dac_V=dac_vpp).solve(1200)
    print(f"  eco propio en ADC durante TX (250 ohm): {abs(v['ADC'])*1e3:.0f} mVpp  (rango lineal ADC ~2300 mVpp)")
    v = build(p, True, None, dac_V=dac_vpp).solve(1200)
    print(f"  eco propio con terminales abiertas: LA={abs(v['LA'])*1e3:.0f} mVpp, ADC={abs(v['ADC'])*1e3:.0f} mVpp (puede recortar, no importa en FSK)")
    # Imagen del DAC (38.4 kHz - 2.2 kHz)
    for f in (36200, 37200, 40600):
        v = build(p, True, 250, dac_V=1.0).solve(f)
        print(f"  imagen DAC f={f} Hz: atenuación lazo vs 1700 Hz = {db((v['HP']-v['HN'])/ (lambda v: v['HP']-v['HN'])(build(p, True, 250, dac_V=1.0).solve(1700))):.1f} dB")

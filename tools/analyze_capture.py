"""
analyze_capture.py — Analiza una captura cruda del ADC hecha con el comando
"capture" del firmware (o cualquier lista de cuentas ADC).

  python analyze_capture.py captura.txt                 # estadísticas + tramas
  python analyze_capture.py captura.txt --plot cap.png  # además, gráfica de diagnóstico
  python analyze_capture.py captura.txt --fs 38400 --gain 2.66

Requiere: numpy, scipy, matplotlib (pip install numpy scipy matplotlib)
"""
import argparse, re, sys
import numpy as np
import hart_dsp as H

ADC_MV_PER_COUNT = 3300/4095   # aprox. atenuación 12 dB del ESP32

def load(path):
    fs = None; vals = []; ignored = 0
    with open(path, 'r', errors='ignore') as f:
        for line in f:
            if line.startswith('#'):
                m = re.search(r'fs=([0-9.]+)', line)
                if m: fs = float(m.group(1))
                continue
            # Solo cuentas: una línea con texto es un mensaje del firmware que se coló entre
            # las muestras (p. ej. "[hart] ..."); sus números NO son muestras del ADC.
            if not re.fullmatch(r'[\d,\s]*', line):
                ignored += 1
                continue
            vals += [int(v) for v in re.findall(r'\d+', line)]
    if ignored:
        print(f"(se ignoraron {ignored} lineas con texto: mensajes intercalados en la captura)")
    return np.array(vals, dtype=float), fs

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('file'); ap.add_argument('--fs', type=float, default=None)
    ap.add_argument('--gain', type=float, default=2.66, help='ganancia lazo->ADC del front-end a 1200 Hz')
    ap.add_argument('--cd-on', type=float, default=165); ap.add_argument('--cd-off', type=float, default=140)
    ap.add_argument('--plot', default=None)
    a = ap.parse_args()
    x, fs_file = load(a.file)
    fs = a.fs or fs_file or 38400.0
    if len(x) == 0: sys.exit('sin muestras')
    pp = x.max() - x.min()
    print(f"{len(x)} muestras, fs={fs:.1f} Hz, {len(x)/fs:.3f} s")
    print(f"ADC: media={x.mean():.0f} cuentas ({x.mean()*ADC_MV_PER_COUNT:.0f} mV), pp={pp:.0f} cuentas "
          f"(~{pp*ADC_MV_PER_COUNT:.0f} mVpp en ADC, ~{pp*ADC_MV_PER_COUNT/a.gain:.0f} mVpp en el lazo)")
    if x.min() < 50 or x.max() > 4045: print("AVISO: la señal toca los rieles del ADC (recorte).")
    if abs(x.mean()*ADC_MV_PER_COUNT - 1320) > 150: print("AVISO: la media no está cerca de VREF=1.32 V; revisa el divisor R12/R13.")
    # Espectro
    from scipy.signal import welch
    f, P = welch(x - x.mean(), fs=fs, nperseg=min(4096, len(x)))
    def band(f0, bw=60): return P[(f > f0-bw) & (f < f0+bw)].max(initial=0)
    print("Potencia relativa: 1200 Hz {:.1f} dB | 2200 Hz {:.1f} dB | 60 Hz {:.1f} dB | 50 Hz {:.1f} dB".format(
        *(10*np.log10(band(q)+1e-12) - 10*np.log10(P.max()+1e-12) for q in (1200, 2200, 60, 50))))
    frames, d = H.decode_stream(x, fs_in=fs, cd_on=a.cd_on, cd_off=a.cd_off)
    for n, ev in d.events: print(f"  t={n*d.decim/fs:8.3f} s  {ev}")
    for fr in frames:
        kind = {0x02: 'STX', 0x82: 'STX', 0x06: 'ACK', 0x86: 'ACK', 0x01: 'BACK', 0x81: 'BACK'}.get(fr['delim'], '?')
        print(f"  {'OK ' if fr['ok'] else 'ERR'} {kind} addr={bytes(fr['addr']).hex()} cmd={fr['cmd']} "
              f"datos={bytes(fr['data']).hex()} pre={fr['npre']}")
    bad = sum(1 for (_, b, fl) in d.out if fl and b >= 0)
    print(f"bytes: {len(d.out)} demodulados, {bad} con error de paridad/framing; tramas: {len(frames)}")
    if a.plot:
        import matplotlib; matplotlib.use('Agg')
        import matplotlib.pyplot as plt
        d2 = H.Demod(fs_in=fs, cd_on=a.cd_on, cd_off=a.cd_off); d2.push(x, keep_trace=True)
        tr = np.array([(m, amp, cd) for (m, amp, cd) in d2.trace])
        t = np.arange(len(x))/fs; td = np.arange(len(tr))*d2.decim/fs
        fig, ax = plt.subplots(3, 1, figsize=(11, 8.5))
        ax[0].plot(t*1e3, x, lw=0.6); ax[0].set_ylabel('cuentas ADC'); ax[0].set_title('Señal cruda en el ADC (GPIO34)')
        ax[0].axhline(1320/ADC_MV_PER_COUNT, color='gray', ls=':', lw=0.8)
        ax[1].plot(td*1e3, tr[:, 0], lw=0.6, label='métrica m (+1 = 1200 Hz, -1 = 2200 Hz)')
        ax[1].plot(td*1e3, tr[:, 2]*1.2, lw=1.2, label='portadora detectada')
        ax[1].set_ylim(-1.3, 1.4); ax[1].legend(loc='lower right', fontsize=8); ax[1].set_ylabel('demodulador')
        ax[1].set_xlabel('tiempo (ms)')
        ax[2].semilogy(f, P + 1e-12, lw=0.8)
        for q, c in ((1200, 'g'), (2200, 'g'), (60, 'r'), (50, 'r')): ax[2].axvline(q, color=c, ls=':', lw=0.8)
        ax[2].set_xlim(0, 6000); ax[2].set_xlabel('Hz'); ax[2].set_ylabel('PSD'); ax[2].set_title('Espectro (verde: tonos HART, rojo: red eléctrica)')
        fig.tight_layout(); fig.savefig(a.plot, dpi=110)
        print(f"gráfica guardada en {a.plot}")

if __name__ == '__main__':
    main()

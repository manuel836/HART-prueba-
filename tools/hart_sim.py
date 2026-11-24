"""
hart_sim.py — Canal simulado (lazo + front-end + ADC del ESP32) y pruebas
de robustez del demodulador de referencia.
"""
import numpy as np
from scipy.signal import bilinear, lfilter
import hart_dsp as H

FS_ANALOG = 384000.0
ADC_LSB = 3.3/4095        # V por cuenta (aprox. atenuación 12 dB del ESP32)
VREF = 1.32

def afe_rx_filter(x, fs=FS_ANALOG, G=100e3/33e3, fh=482.0, fl=4081.0, faa=15915.0):
    """Modelo del front-end RX: inversor pasa-banda + antialias (polos reales)."""
    wh, wl, wa = 2*np.pi*fh, 2*np.pi*fl, 2*np.pi*faa
    # H(s) = -G * s/(s+wh) * wl/(s+wl) * wa/(s+wa)
    num = np.array([-G*wl*wa, 0.0])
    den = np.polymul(np.polymul([1, wh], [1, wl]), [1, wa])
    b, a = bilinear(num, den, fs)
    return lfilter(b, a, x)

def cable_tilt(x, fs=FS_ANALOG, fc=None):
    if fc is None: return x
    w = 2*np.pi*fc
    b, a = bilinear([w], [1, w], fs)
    return lfilter(b, a, x)

def make_rx_signal(frame, rng, vpp_loop=0.25, noise_vrms_loop=0.0, hum_vpp=0.0, hum_f=60.0,
                   fs_err=0.0, tone_err=0.0, adc_noise_counts=6.0, tilt_fc=None,
                   pre_silence=0.05, post_silence=0.05, fs_adc=38400.0):
    """Genera muestras ADC (cuentas) tal como las vería el ESP32."""
    sig = H.modulate(frame, FS_ANALOG, amp=vpp_loop/2,
                     f_mark=H.F_MARK*(1+tone_err), f_space=H.F_SPACE*(1+tone_err),
                     baud=H.BAUD*(1+tone_err), phase0=rng.uniform(0, 2*np.pi))
    pad0 = np.zeros(int(pre_silence*FS_ANALOG)); pad1 = np.zeros(int(post_silence*FS_ANALOG))
    v = np.concatenate([pad0, sig, pad1])
    v = cable_tilt(v, fc=tilt_fc)
    t = np.arange(len(v))/FS_ANALOG
    if hum_vpp: v = v + hum_vpp/2*np.sin(2*np.pi*hum_f*t + rng.uniform(0, 6.28))
    if noise_vrms_loop: v = v + rng.normal(0, noise_vrms_loop, len(v))
    vadc = afe_rx_filter(v) + VREF
    # muestreo por el ADC con error de reloj
    fs_real = fs_adc*(1+fs_err)
    tn = np.arange(0, t[-1], 1/fs_real)
    s = np.interp(tn, t, vadc)
    counts = s/ADC_LSB + rng.normal(0, adc_noise_counts, len(s))
    return np.clip(np.round(counts), 0, 4095)

def run_case(name, n_frames=60, seed=1, cd_on=165, cd_off=140, **kw):
    rng = np.random.default_rng(seed)
    ok = 0; nbytes_err = 0
    for i in range(n_frames):
        data = bytes(rng.integers(0, 256, rng.integers(0, 25)).tolist())
        addr = [0x80 | rng.integers(0, 64)]
        st = [0x00, rng.integers(0, 256)]
        fr = H.build_frame(0x06, addr, int(rng.integers(0, 256)), data, n_pre=5, status=st)
        x = make_rx_signal(fr, rng, **kw)
        frames, d = H.decode_stream(x, cd_on=cd_on, cd_off=cd_off)
        good = [f for f in frames if f['ok'] and f['data'] == list(st) + list(data)]
        ok += 1 if good else 0
    print(f"{name:55s}: {ok}/{n_frames} tramas OK")
    return ok/n_frames

if __name__ == '__main__':
    run_case("nominal 250 mVpp, 250 ohm")
    run_case("mínimo de la norma 120 mVpp", vpp_loop=0.12)
    run_case("120 mVpp + ruido 5 mVrms en lazo", vpp_loop=0.12, noise_vrms_loop=0.005)
    run_case("250 mVpp + hum 60 Hz 1 Vpp", hum_vpp=1.0)
    run_case("250 mVpp + hum 50 Hz 1 Vpp", hum_vpp=1.0, hum_f=50)
    run_case("reloj ADC +2 %", fs_err=+0.02)
    run_case("reloj ADC -2 %", fs_err=-0.02)
    run_case("tonos/baud del transmisor +1 % (límite norma)", tone_err=0.01)
    run_case("tonos/baud del transmisor -1 % (límite norma)", tone_err=-0.01)
    run_case("cable largo (tilt, polo 2 kHz)", tilt_fc=2000)
    run_case("ruido ADC fuerte (20 cuentas rms)", adc_noise_counts=20)
    run_case("combinado: 150 mVpp, hum, +1.5% reloj, -1% tonos, ruido", vpp_loop=0.15, hum_vpp=0.5,
             fs_err=0.015, tone_err=-0.01, noise_vrms_loop=0.003, adc_noise_counts=10)
    # Debe NO detectar portadora a 80 mVpp
    rng = np.random.default_rng(5)
    fr = H.build_frame(0x06, [0x80], 0, b'', status=[0, 0])
    x = make_rx_signal(fr, rng, vpp_loop=0.07)
    frames, d = H.decode_stream(x, cd_on=165, cd_off=140)
    print(f"{'70 mVpp (debe ignorarse)':55s}: eventos CD = {[e[1] for e in d.events]}, tramas = {len(frames)}")

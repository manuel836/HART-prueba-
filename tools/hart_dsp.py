"""
hart_dsp.py — Implementación de referencia (Python) del módem HART por software.
Es el "gemelo" del código C++ del firmware: mismo algoritmo, sirve para
simular, generar vectores de prueba y analizar capturas reales del ESP32.

Capa física: Bell 202 FSK, 1200 bps, marca(1)=1200 Hz, espacio(0)=2200 Hz,
UART 8 datos + paridad impar + 1 stop (11 bits/carácter).
"""
import numpy as np

BAUD = 1200.0
F_MARK = 1200.0
F_SPACE = 2200.0

# ----------------------------------------------------------------- tramas
def odd_parity_bit(b):
    return 0 if bin(b).count('1') % 2 == 1 else 1

def byte_bits(b):
    """11 bits de un carácter HART: start(0), 8 datos LSB primero, paridad impar, stop(1)."""
    bits = [0] + [(b >> i) & 1 for i in range(8)] + [odd_parity_bit(b), 1]
    return bits

def checksum(bs):
    c = 0
    for b in bs:
        c ^= b
    return c

def build_frame(delim, addr, cmd, data=b'', n_pre=5, status=None):
    body = bytes([delim]) + bytes(addr) + bytes([cmd])
    payload = (bytes(status) if status is not None else b'') + bytes(data)
    body += bytes([len(payload)]) + payload
    return bytes([0xFF]*n_pre) + body + bytes([checksum(body)])

# ------------------------------------------------------------- modulador
def modulate(frame_bytes, fs, amp=1.0, lead_bits=2, tail_bits=1, ramp_bits=1.0,
             f_mark=F_MARK, f_space=F_SPACE, baud=BAUD, phase0=0.0):
    """FSK de fase continua. Devuelve muestras float (amplitud pico 'amp')."""
    bits = [1]*lead_bits
    for b in frame_bytes:
        bits += byte_bits(b)
    bits += [1]*tail_bits
    n_total = int(round(len(bits) * fs / baud))
    t_idx = np.arange(n_total)
    bit_idx = np.minimum((t_idx * baud / fs).astype(int), len(bits) - 1)
    freqs = np.where(np.array(bits)[bit_idx] == 1, f_mark, f_space)
    phase = phase0 + 2*np.pi*np.cumsum(freqs)/fs
    y = amp*np.sin(phase)
    nr = int(ramp_bits*fs/baud)
    if nr > 0:
        ramp = np.linspace(0, 1, nr)
        y[:nr] *= ramp
        y[-nr:] *= ramp[::-1]
    return y

# ----------------------------------------------------------- demodulador
class Demod:
    """
    Demodulador no coherente por correladores en cuadratura (ventana = 1 bit),
    con detección de portadora por histéresis y UART por software con
    recuperación de reloj en cada flanco de start.
    Debe ser idéntico (en lógica) a hart::FskRx en C++.
    """
    def __init__(self, fs_in=38400.0, decim=4, cd_on=40.0, cd_off=25.0, hp_fc=400.0,
                 f_mark=F_MARK, f_space=F_SPACE, baud=BAUD):
        self.decim = decim
        self.fs = fs_in / decim
        self.nb = self.fs / baud               # muestras por bit (float)
        self.N = int(round(self.nb))           # largo del correlador
        k = np.arange(self.N)
        w1 = 2*np.pi*f_mark/self.fs; w2 = 2*np.pi*f_space/self.fs
        self.c1 = np.cos(w1*k); self.s1 = np.sin(w1*k)
        self.c2 = np.cos(w2*k); self.s2 = np.sin(w2*k)
        # HPF Butterworth 2º orden (bilineal) para quitar DC y 50/60 Hz
        from scipy.signal import butter
        self.hb, self.ha = butter(2, hp_fc/(self.fs/2), 'high')
        self.cd_on, self.cd_off = cd_on, cd_off
        self.reset()

    def reset(self):
        self.acc = 0.0; self.acc_n = 0
        self.zi = np.zeros(2); self.xh = [0.0, 0.0]; self.yh = [0.0, 0.0]; self.hp_init = False
        self.buf = np.zeros(self.N); self.bi = 0
        self.m_prev = 0.0
        self.amp_s = 0.0
        self.cd = False; self.cd_cnt = 0
        self.state = 'HUNT'; self.armed = False
        self.until = 0.0; self.bitk = 0; self.bits = []
        self.n = 0
        self.out = []          # (n, byte, flags)
        self.events = []       # (n, 'CD_ON'/'CD_OFF')
        self.trace = []        # opcional: (m, amp, cd)

    def _biquad(self, x):
        b, a = self.hb, self.ha
        if not self.hp_init:
            # arranque en régimen permanente para DC: evita un falso CD al encender
            self.xh = [x, x]; self.yh = [0.0, 0.0]; self.hp_init = True
        y = b[0]*x + b[1]*self.xh[0] + b[2]*self.xh[1] - a[1]*self.yh[0] - a[2]*self.yh[1]
        self.xh = [x, self.xh[0]]; self.yh = [y, self.yh[0]]
        return y

    def push(self, samples, keep_trace=False):
        for x in samples:
            self.acc += x; self.acc_n += 1
            if self.acc_n < self.decim:
                continue
            xd = self.acc / self.decim; self.acc = 0.0; self.acc_n = 0
            self._process(self._biquad(xd), keep_trace)

    def _process(self, y, keep_trace):
        N = self.N
        self.buf[self.bi] = y; self.bi = (self.bi + 1) % N
        # buf ordenado del más nuevo (k=0) al más viejo (k=N-1)
        idx = (self.bi - 1 - np.arange(N)) % N
        v = self.buf[idx]
        i1 = v @ self.c1; q1 = v @ self.s1
        i2 = v @ self.c2; q2 = v @ self.s2
        e1 = i1*i1 + q1*q1; e2 = i2*i2 + q2*q2
        m = (e1 - e2) / (e1 + e2 + 1e-9)          # +1 = marca(1), -1 = espacio(0)
        amp = 2.0*np.sqrt(e1 + e2)/N              # amplitud pico estimada
        self.amp_s += (amp - self.amp_s) * 0.25   # suavizado ~4 muestras (media bit)
        # ---- detección de portadora con histéresis
        if not self.cd:
            if self.amp_s > self.cd_on:
                self.cd_cnt += 1
                if self.cd_cnt >= N//2:
                    self.cd = True; self.cd_cnt = 0
                    self.events.append((self.n, 'CD_ON'))
                    self.state = 'HUNT'; self.armed = False
            else:
                self.cd_cnt = 0
        else:
            if self.amp_s < self.cd_off:
                self.cd_cnt += 1
                if self.cd_cnt >= 2*N:
                    self.cd = False; self.cd_cnt = 0
                    self.events.append((self.n, 'CD_OFF'))
                    if self.state == 'RX':
                        self.out.append((self.n, -1, 4))   # byte abortado
                    self.state = 'HUNT'; self.armed = False
            else:
                self.cd_cnt = 0
        # ---- UART por software
        if self.cd:
            if self.state == 'HUNT':
                if m > 0:
                    self.armed = True
                elif self.armed and self.m_prev > 0 and m <= 0:
                    # flanco marca->espacio: inicio del bit de start
                    d = self.m_prev / (self.m_prev - m)      # fracción después de n-1
                    t_cross_rel = (d - 1.0)                   # relativo a n
                    self.until = t_cross_rel + 0.5*self.nb    # muestras hasta el centro del bit 0
                    self.state = 'RX'; self.bitk = 0; self.bits = []
            elif self.state == 'RX':
                self.until -= 1.0
                if self.until <= 0.0:
                    frac = 1.0 + self.until                  # posición entre n-1 (0) y n (1)
                    mk = self.m_prev + (m - self.m_prev)*frac
                    self.bits.append(1 if mk > 0 else 0)
                    self.bitk += 1
                    self.until += self.nb
                    if self.bitk == 11:
                        b = self.bits
                        val = sum(b[1+i] << i for i in range(8))
                        flags = 0
                        if b[0] != 0: flags |= 2
                        if (sum(b[1:10]) % 2) != 1: flags |= 1   # paridad impar
                        if b[10] != 1: flags |= 2                # framing
                        self.out.append((self.n, val, flags))
                        self.state = 'HUNT'; self.armed = (b[10] == 1)
        if keep_trace:
            self.trace.append((m, amp, self.cd))
        self.m_prev = m
        self.n += 1

# ------------------------------------------------------------- parser
class FrameParser:
    """Arma tramas a partir de bytes demodulados (busca >=2 preámbulos 0xFF)."""
    VALID_DELIM = {0x01, 0x02, 0x06, 0x81, 0x82, 0x86}
    def __init__(self):
        self.frames = []; self.reset()
    def reset(self):
        self.st = 'PRE'; self.npre = 0; self.cur = None; self.need = 0; self.err = 0
    def carrier_lost(self):
        self.reset()
    def push(self, b, flags):
        if b < 0:
            self.reset(); return
        if self.st == 'PRE':
            if flags == 0 and b == 0xFF:
                self.npre += 1
            elif flags == 0 and self.npre >= 2 and b in self.VALID_DELIM:
                self.cur = dict(npre=self.npre, delim=b, addr=[], cmd=None, bc=None, data=[], err=0)
                self.alen = 5 if (b & 0x80) else 1
                self.nexp = (b >> 5) & 3
                self.st = 'ADDR'; self.body = [b]
            else:
                self.npre = 0
            return
        self.body.append(b)
        if flags: self.cur['err'] |= flags
        c = self.cur
        if self.st == 'ADDR':
            c['addr'].append(b)
            if len(c['addr']) == self.alen:
                self.st = 'EXP' if self.nexp else 'CMD'; c['exp'] = []
        elif self.st == 'EXP':
            c['exp'].append(b)
            if len(c['exp']) == self.nexp: self.st = 'CMD'
        elif self.st == 'CMD':
            c['cmd'] = b; self.st = 'BC'
        elif self.st == 'BC':
            c['bc'] = b; self.st = 'DATA' if b else 'CHK'
        elif self.st == 'DATA':
            c['data'].append(b)
            if len(c['data']) == c['bc']: self.st = 'CHK'
        elif self.st == 'CHK':
            c['chk_ok'] = (checksum(self.body[:-1]) == b)
            c['ok'] = c['chk_ok'] and c['err'] == 0
            self.frames.append(c)
            self.reset()

def decode_stream(samples, fs_in=38400.0, **kw):
    d = Demod(fs_in=fs_in, **kw)
    d.push(samples)
    p = FrameParser()
    for (_, b, f) in d.out:
        p.push(b, f)
    return p.frames, d

# ------------------------------------------------- utilidades de aplicación
def unpack_ascii(bs):
    out = []
    for i in range(0, len(bs) - len(bs) % 3, 3):
        v = (bs[i] << 16) | (bs[i+1] << 8) | bs[i+2]
        for sh in (18, 12, 6, 0):
            c = (v >> sh) & 0x3F
            if c < 0x20: c |= 0x40
            out.append(chr(c))
    return ''.join(out)

def pack_ascii(s, nbytes):
    s = s.upper().ljust(nbytes*4//3)[:nbytes*4//3]
    out = bytearray()
    for i in range(0, len(s), 4):
        v = 0
        for ch in s[i:i+4]:
            v = (v << 6) | (ord(ch) & 0x3F)
        out += bytes([(v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF])
    return bytes(out)

# SPDX-License-Identifier: MIT
"""Searches GPS satellites in raw samples of the K140 core with every plausible format. usage: acq.py FILE"""
import itertools, sys
import numpy as np
G2 = [5, 6, 7, 8, 17, 18, 139, 140, 141, 251, 252, 254, 255, 256, 257, 258, 469, 470, 471, 472, 473, 474, 509, 512, 513, 514, 515, 516, 859, 860, 861, 862]
def ca(prn):
    g1 = [1] * 10; g2 = [1] * 10; a = []; b = []
    for _ in range(1023):
        a.append(g1[9]); b.append(g2[9]); g1 = [g1[2] ^ g1[9]] + g1[:9]; g2 = [g2[1] ^ g2[2] ^ g2[5] ^ g2[7] ^ g2[8] ^ g2[9]] + g2[:9]
    d = G2[prn - 1]; return 1 - 2 * (np.array(a) ^ np.roll(b, d))
CODES = {p: ca(p) for p in range(1, 33)}
def search(x, fs, center=0.0, span=6000, blocks=40, coherent=1, prns=range(1, 33)):
    """best peak to noise ratio per satellite: x complex samples, fs in multiples of 1.023 MHz"""
    n = int(1023 * fs) * coherent; blocks = min(blocks, len(x) // n); X = x[:blocks * n].reshape(blocks, n); t = np.arange(n) / (fs * 1.023e6); out = []
    codes = {p: np.conj(np.fft.fft(np.tile(np.repeat(CODES[p], int(fs)), coherent))) for p in prns}; step = 500 / coherent; best = {p: (0, 0, 0) for p in prns}
    for f in np.arange(center - span, center + span + 1, step):
        F = np.fft.fft(X * np.exp(-2j * np.pi * f * t), axis=1)
        for p in prns:
            c = (np.abs(np.fft.ifft(F * codes[p], axis=1)) ** 2).sum(0); k = int(c.argmax()); r = (c[k] - c.mean()) / c.std()
            if r > best[p][0]: best[p] = (float(r), float(f), k)
    return sorted(((r, p, f, k) for p, (r, f, k) in best.items()), reverse=True)
def formats(b):
    lo, hi = b & 15, b >> 4; s2 = np.array([1, 3, -1, -3], float); s2b = np.array([1, -1, 3, -3], float); tc = np.array([0, 1, -2, -1], float); s4 = np.array([(v if v < 8 else v - 16) + .5 for v in range(16)]); sm = np.array([(1 if v < 8 else -1) * ((v & 7) + .5) for v in range(16)])
    ni = np.stack([lo, hi], 1).ravel(); nr = np.stack([hi, lo], 1).ravel()
    for name, q in (('lo first', ni), ('hi first', nr)):
        for tn, t in (('sign-mag', s2), ('mag-sign', s2b), ('two', tc)): yield f'2+2 bit {name} {tn}', t[q & 3] + 1j * t[q >> 2]
        yield f'1+1+.. bits 1,3 {name}', (1 - 2. * (q >> 1 & 1)) + 1j * (1 - 2. * (q >> 3))
    for tn, t in (('two', s4), ('sign-mag', sm)): yield f'4+4 bit {tn}', t[lo] + 1j * t[hi]
if __name__ == '__main__':
    b = np.fromfile(sys.argv[1], np.uint8)[0x10000:]; h = np.bincount(np.concatenate([b & 15, b >> 4]), minlength=16); print('nibbles', h); res = []
    for name, x in formats(b):
        for fs in (2, 4, 8, 16):
            for c in (0.0, 96250.0, -96250.0):
                r = search(x[:int(1023 * fs) * 20], fs, c, 5000, 20); res.append((r[0][0], name, fs, c, [(q[1], round(q[0], 1), int(q[2] - c)) for q in r[:4]]))
    for r in sorted(res, reverse=True)[:10]: print(r)

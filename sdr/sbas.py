# SPDX-License-Identifier: MIT
"""Looks for SBAS satellites (codes 120-138; EGNOS: 121, 123, 136) in a gapless recording of fw/stream.c. usage: sbas.py FILE SECONDS [GPS numbers as a check...]
They stand still in the sky, so their frequency is that of the receiver's clock error. A symbol has 2 ms: 2 ms in phase, both possible beginnings, then energies."""
import os, sys; os.environ['OPENBLAS_NUM_THREADS'] = '1'; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from multiprocessing import Pool
s2 = np.array([1, 3, -1, -3], np.float32); N = 8184; FS = 8 * 1.0230625e6
DELAY = dict(zip(range(120, 139), [145, 175, 52, 21, 237, 235, 886, 657, 634, 762, 355, 1012, 176, 603, 130, 359, 595, 68, 386]))
GPS = dict(zip(range(1, 33), [5, 6, 7, 8, 17, 18, 139, 140, 141, 251, 252, 254, 255, 256, 257, 258, 469, 470, 471, 472, 473, 474, 509, 512, 513, 514, 515, 516, 859, 860, 861, 862]))
def code(p):
    a = [1] * 10; b = [1] * 10; x = []; y = []
    for _ in range(1023):
        x.append(a[9]); y.append(b[9]); a = [a[2] ^ a[9]] + a[:9]; b = [b[1] ^ b[2] ^ b[5] ^ b[7] ^ b[8] ^ b[9]] + b[:9]
    d = {**DELAY, **GPS}[p]; return 1 - 2.0 * np.array([x[i] ^ y[(i - d) % 1023] for i in range(1023)])
def load(path, ms):
    b = np.memmap(path, np.uint8, 'r')[:ms * N // 2]; q = np.stack([b & 15, b >> 4], 1).ravel(); M = len(q) // N
    return (s2[q & 3] + 1j * s2[q >> 2]).astype(np.complex64)[:M * N].reshape(M, N)
def one(a):
    path, p, ms, lo, hi = a; X = load(path, ms); M = len(X); t = np.arange(N) / FS; c = np.conj(np.fft.fft(np.repeat(code(p), 8))); best = (0,)
    for r in range(0, 1000, 200):
        F = np.fft.fft(X * np.exp(-2j * np.pi * r * t).astype(np.complex64), axis=1)
        for k in range(lo, hi):
            f = k * 1000 + r; C = np.fft.ifft(np.roll(F, -k, axis=1) * c, axis=1); C *= np.exp(-2j * np.pi * ((r * np.arange(M) * N / FS) % 1))[:, None]; dop = f - 96250; d = -.5 - dop / 1575.42e6 * N
            for h in (0, 1):
                E = np.abs(C[h:M - 1:2] + C[h + 1:M:2]) ** 2 if (M - h) % 2 == 0 else np.abs(C[h:M - 1:2][: (M - h) // 2] + C[h + 1:M:2][: (M - h) // 2]) ** 2
                T = np.zeros(N)
                for g in range(0, len(E), 20): T += np.roll(E[g:g + 20].sum(0), int(round(d * 2 * g)))
                i = int(T.argmax()); best = max(best, (float((T[i] - T.mean()) / T.std()), p, dop, i / 8, h))
    return best
if __name__ == '__main__':
    ms = int(float(sys.argv[2]) * 1000); lo, hi = (int(x) for x in os.environ.get('KHZ', '91,102').split(','))
    with Pool(8) as pool: R = sorted(pool.map(one, [(sys.argv[1], p, ms, lo, hi) for p in list(DELAY) + [int(x) for x in sys.argv[3:]]]), reverse=True)
    for r, p, d, c, h in R: print(f'{p:4} {r:5.1f} sigma, {d:6} Hz, code {c:7.2f}')

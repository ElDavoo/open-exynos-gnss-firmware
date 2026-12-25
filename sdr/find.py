# SPDX-License-Identifier: MIT
"""Finds GPS satellites in raw samples of the K140 core. usage: find.py FILE [PRN,...] [MILLISECONDS]
Format: 8 x 1.0230625 MHz (the chip's clock is 61 ppm fast against GPS), one byte = two samples, low half first; bits 0-1 I, 2-3 Q, each
magnitude (1 or 3) and sign. The signal lies 96.25 kHz above zero, plus Doppler."""
import os, sys; os.environ['OPENBLAS_NUM_THREADS'] = '1'; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from acq import CODES
import numpy as np
from multiprocessing import Pool
s2 = np.array([1, 3, -1, -3], np.float32); N = 8184
def load(path, ms):
    b = np.fromfile(path, np.uint8)[:1024 * 1000]; q = np.stack([b & 15, b >> 4], 1).ravel(); x = (s2[q & 3] + 1j * s2[q >> 2]).astype(np.complex64); M = min(len(x) // N, ms); return x[:M * N].reshape(M, N)
def one(a):
    path, p, ms = a; X = load(path, ms); M = len(X); t = np.arange(N) / (8 * 1.0230625e6); code = np.conj(np.fft.fft(np.repeat(CODES[p], 8))); best = (0,)
    for r in (0, 250, 500, 750):
        F = np.fft.fft(X * np.exp(-2j * np.pi * r * t).astype(np.complex64), axis=1)
        for k in range(int(os.environ.get("LO", 89)), int(os.environ.get("HI", 104))):
            f = k * 1000 + r; C = np.abs(np.fft.ifft(np.roll(F, -k, axis=1) * code, axis=1)) ** 2; dop = f - 96250; d = -.5 - dop / 1575.42e6 * N
            T = sum(np.roll(C[a:a + 4].sum(0), int(round(d * a))) for a in range(0, M - 3, 4)); i = int(T.argmax()); best = max(best, (float((T[i] - T.mean()) / T.std()), p, dop, i / 8))
    return best
if __name__ == '__main__':
    P = [int(p) for p in sys.argv[2].split(',')] if len(sys.argv) > 2 else list(range(1, 33)); ms = int(sys.argv[3]) if len(sys.argv) > 3 else 240
    with Pool() as pool: R = sorted(pool.map(one, [(sys.argv[1], p, ms) for p in P]), reverse=True)
    for r, p, d, c in R: print(f'G{p:02} {r:5.1f} sigma, Doppler with clock error {d:6} Hz, code {c:7.2f}' + ('   <== found' if r > 7.5 else ''))

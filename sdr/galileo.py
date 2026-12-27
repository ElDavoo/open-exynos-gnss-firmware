# SPDX-License-Identifier: MIT
"""Looks for Galileo satellites (E1-B and E1-C, BOC(1,1)) in a gapless recording of fw/stream.c. usage: galileo.py FILE SECONDS CODES.py [threads]
CODES.py: sdr_code_gal.py of PocketSDR (the codes of the Galileo interface document as hexadecimal texts E1B and E1C).
4 ms in phase, then the energies of both parts, shifted by what the Doppler does to the code."""
import os, sys; os.environ['OPENBLAS_NUM_THREADS'] = '1'
import numpy as np, runpy
from multiprocessing import Pool
s2 = np.array([1, 3, -1, -3], np.float32); L = 4 * 8184; FS = 8 * 1.0230625e6; LO, HI, STEP = -6000, 6000, 125
def load(path, n):
    b = np.memmap(path, np.uint8, 'r')[:n * L // 2]; q = np.stack([b & 15, b >> 4], 1).ravel(); M = len(q) // L
    return (s2[q & 3] + 1j * s2[q >> 2]).astype(np.complex64)[:M * L].reshape(M, L)
def replica(text):
    c = np.array([1 - 2 * int(x) for x in bin(int('1' + text[:1023], 16))[3:]], np.float32); assert len(c) == 4092
    return np.conj(np.fft.fft((c[:, None] * np.array([1] * 4 + [-1] * 4, np.float32)).ravel())).astype(np.complex64)
def one(a):
    path, n, codes, dop = a; X = load(path, n); f = 96250 + dop; t = np.arange(L) / FS; out = {}
    w = np.exp(-2j * np.pi * f * t).astype(np.complex64); F = np.fft.fft(X * w, axis=1).astype(np.complex64); d = -4 * (.5 + dop / 1575.42e6 * 8184); g = 10
    for name, pair in codes.items():
        T = np.zeros(L)
        for m in range(0, len(F) - g + 1, g):
            E = sum((np.abs(np.fft.ifft(F[m:m + g] * R, axis=1)) ** 2).sum(0) for R in pair); T += np.roll(E, int(round(d * (m + g / 2))))
        i = int(T.argmax()); out[name] = (float((T[i] - T.mean()) / T.std()), dop, i / 8)
    return out
if __name__ == '__main__':
    C = runpy.run_path(sys.argv[3]); n = int(float(sys.argv[2]) * 250); codes = {f'E{k + 1:02}': (replica(C['E1B'][k]), replica(C['E1C'][k])) for k in range(36)}
    with Pool(int(sys.argv[4]) if len(sys.argv) > 4 else 8) as p: R = p.map(one, [(sys.argv[1], n, codes, d) for d in range(LO, HI + 1, STEP)], chunksize=1)
    best = sorted(((max(r[k] for r in R), k) for k in codes), reverse=True)
    for (s, d, c), k in best[:14]: print(f'{k} {s:5.1f} sigma, {d:6} Hz, code {c:8.2f}')

# SPDX-License-Identifier: MIT
"""Finds the code that the correlation engine used, from out/NAME.samples of fw/kind.c. usage: kind.py FILE [PERIODS]
Channels 0 and 1 use the code of GPS 1 and tell the exact time. PERIODS: the code repeats after so many ms (1)"""
import sys, struct, numpy as np
b = open(sys.argv[1], 'rb').read(); h = struct.unpack_from('<12I', b); assert h[0] == 0x444e494b; PER = int(sys.argv[2]) if len(sys.argv) > 2 else 1
s2 = np.array([1, 3, -1, -3], np.float32); raw = np.frombuffer(b, np.uint8, h[1] * 1024, 0x1000); q = np.stack([raw & 15, raw >> 4], 1).ravel(); s = s2[q & 3] + 1j * s2[q >> 2]
now, t0 = h[6] * 32, h[11] % 4096; first = now - (now - t0) % 4096                                   # ticks; blocks begin at t0 + 4096 n
seen = {}; Y = []; T = []; K = []
for i in range(h[4]):
    e = struct.unpack_from('<I', b, 0x80000 + 100 * i)[0]; v = np.frombuffer(b, np.int8, 80, 0x80000 + 100 * i + 12).astype(np.float32); k = seen.get(e, 0); seen[e] = k + 1
    Y.append(v[0::2] + 1j * v[1::2]); T.append((h[3] / 128 + e * 85 * 16 + k * 16368 - first) / 2); K.append((e, k))
def ca(x, y):
    a = [1] * 10; g = [1] * 10; o = []
    for _ in range(1023): o.append(1 - 2 * (a[9] ^ g[x - 1] ^ g[y - 1])); a = [a[2] ^ a[9]] + a[:9]; g = [g[1] ^ g[2] ^ g[5] ^ g[7] ^ g[8] ^ g[9]] + g[:9]
    return np.array(o, float)
R = np.fft.ifft(np.fft.fft(s, 1 << 20) * np.conj(np.fft.fft(np.repeat(ca(2, 6), 8), 1 << 20))); D = np.arange(-6000, 6000); A = np.zeros(len(D)); n = 0
for (e, k), t, y in zip(K, T, Y):
    a = int(round(t)) + D
    if e > 1 or a[0] < 0 or a[-1] + 8300 > len(s): continue
    A += np.abs(sum(np.conj(R[a + 2 * p]) * y[p] for p in range(40))) ** 2; n += 1
d = int(D[A.argmax()]); print(f'{n} entries of GPS 1: {d} samples late, {A.max() / A.mean():.1f} times the mean; entries of the others:', sum(k[0] > 1 for k in K))
N = 8184; res = []
for part in range(PER):
    c = np.zeros(N, complex)
    for (e, k), t, y in zip(K, T, Y):
        a = int(round(t)) + d
        if (len(sys.argv) > 3 and e != int(sys.argv[3])) or (e < 2 and len(sys.argv) <= 3) or k % PER != part or a < 0 or a + N + 80 > len(s): continue
        for p in range(40): c += y[p] * np.conj(s[a + 2 * p:a + 2 * p + N])
    if not c.any(): continue
    c = (c * np.exp(-1j * np.angle((c ** 2).sum()) / 2)); ratio = (c.real ** 2).sum() / (c.imag ** 2).sum(); c = c.real
    for per in (8, 4): o = max(range(per), key=lambda o: np.abs(np.roll(c, -o).reshape(-1, per).sum(1)).sum()); x = np.roll(c, -o).reshape(-1, per).sum(1); print(f'part {part}: real/imaginary {ratio:.1f}; chips of {per} from {o}:', ''.join('1' if v > 0 else '0' for v in x[:80]), '| weak ones %.2f' % np.percentile(np.abs(x) / np.median(np.abs(x)), 5)) if per == 4 or not res.append(x) else 0
for x in res:
    sg = np.sign(x); best = max((abs(np.fft.ifft(np.fft.fft(sg) * np.conj(np.fft.fft(ca(i, j)))).real).max(), i, j) for i in range(1, 11) for j in range(i + 1, 11)); print('nearest C/A code: stages', best[1:], 'agreement %.0f of 1023; ones %d' % (best[0], (x > 0).sum()))

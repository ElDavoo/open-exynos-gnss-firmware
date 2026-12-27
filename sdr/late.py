# SPDX-License-Identifier: MIT
"""How much later than expected do the raw samples of fw/raw.c come? Compares the place of GPS satellites in them with the measurements of the core. usage: late.py FILE... (written by kgnss with KG_RAW=)"""
import os, sys, numpy as np
LONG = int(os.environ.get("LONG", 1000)); SHIFT = int(os.environ.get("SHIFT", 0)); T = 16369000.; tap = [(2,6),(3,7),(4,8),(5,9),(1,9),(2,10),(1,8),(2,9),(3,10),(2,3),(3,4),(5,6),(6,7),(7,8),(8,9),(9,10),(1,4),(2,5),(3,6),(4,7),(5,8),(6,9),(1,3),(4,6),(5,7),(6,8),(7,9),(8,10),(1,6),(2,7),(3,8),(4,9)]
def ca(p):
    a = [1]*10; g = [1]*10; o = []; x, y = tap[p-1]
    for _ in range(1023): o.append(1-2*(a[9]^g[x-1]^g[y-1])); a = [a[2]^a[9]]+a[:9]; g = [g[1]^g[2]^g[5]^g[7]^g[8]^g[9]]+g[:9]
    return np.repeat(np.array(o, np.float32), 8)
s2 = np.array([1,3,-1,-3], np.float32)
for name in sys.argv[1:]:
    b = open(name, 'rb').read(); i = b.index(b'\n'); h = b[:i].split(); first, clock = int(h[0]) + SHIFT, int(h[1]); q = np.frombuffer(b, np.uint8, offset=i+1); q = np.stack([q & 15, q >> 4], 1).ravel(); s = s2[q & 3] + 1j*s2[q >> 2]
    out = []
    for m in h[2:]:
        num, trx, freq, cn0 = m.decode().split(','); num = int(num)
        if num > 32 or float(cn0) < 20: continue
        F = -float(freq); P = 16369*(1+F/1575.42e6); c = ca(num)[::8]           # P: the period in ticks
        p0 = clock + float(trx)*T - first; p0 -= np.floor(p0/P)*P                  # expected begin of a period, ticks behind the first sample
        tau = np.arange(-24, 25, 2.); E = np.zeros(len(tau))                       # ticks beside it
        for g in range(0, LONG, 10):                                               # 10 ms in phase, then energies
            a = int(np.ceil((p0+g*P)/2)) + 40; n = np.arange(a, a+int(10*P/2)-80); y = s[n]*np.exp(-2j*np.pi*((96250+F)*n*2/T % 1))
            for i, d in enumerate(tau): E[i] += abs((y*c[((2.*n-p0-g*P-d)/P*1023).astype(np.int64) % 1023]).sum())**2
        A = np.sqrt(np.maximum(E-E.min(), 0)); k = lambda d: np.interp(d, tau, A)
        fine = np.arange(-12, 12.01, .1); best = fine[np.argmin([abs(k(x-8)-k(x+8)) + (k(x) < .6*A.max())*1e9 for x in fine])]    # early and late alike
        out.append((num, float(cn0), round(float(best), 1)))
    print(name, first % 2048, 'ticks later than the core says:', out)

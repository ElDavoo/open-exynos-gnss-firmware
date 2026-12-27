# SPDX-License-Identifier: MIT
"""What the 8 bit sums of the engine do to strong signals, and what the places beside the middle can save. Noise: 28 steps with scale 0x40, 21 with 0x70, measured on an SM-T585"""
import numpy as np
rng = np.random.default_rng(1); N = 20*400                              # 8 s of sums of 1 ms
def run(cn0, sigma, save):
    A = sigma*np.sqrt(2*10**(cn0/10)/1000); ph = np.exp(1j*(2*np.pi*3*np.arange(N)/1000 + 1))         # 3 Hz beside
    w = rng.normal(0, sigma, (3, N)) + 1j*rng.normal(0, sigma, (3, N))    # places a chip apart are independent, half a chip: half
    mid = w[1]; e = .5*w[1]+np.sqrt(.75)*w[0]; l = .5*w[1]+np.sqrt(.75)*w[2]
    cut = lambda z: np.clip(np.round(z.real), -128, 127)+1j*np.clip(np.round(z.imag), -128, 127)
    m, e, l = cut(A*ph+mid), cut(A/2*ph+e), cut(A/2*ph+l)
    if save:
        s = e+l; r = np.where(abs(m.real) >= 127, s.real, m.real); i = np.where(abs(m.imag) >= 127, s.imag, m.imag)
        m = np.where((abs(r) > abs(m.real)), r, m.real) + 1j*np.where((abs(i) > abs(m.imag)), i, m.imag)
    p = (abs(m.reshape(-1, 20).sum(1))**2).mean(); no = 2*sigma**2*20
    return 10*np.log10((p-no)/no*50)
print('true   0.5: scale 0x40   scale 0x70   and with the sides')
for c in (30, 35, 38, 40, 42, 44, 46, 48, 50, 52): print(f'{c:4}   {run(c, 28.5, 0):14.1f} {run(c, 21, 0):12.1f} {run(c, 21, 1):12.1f}')

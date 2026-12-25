# SPDX-License-Identifier: MIT
"""usage: aux.py RECORDING.raw [MODULUS]  - where the 4 values of each position lie in the code: centre of the correlation peak for each value and entry number mod MODULUS (firmware built with -DAUX=...)"""
import struct, sys
b = open(sys.argv[1], 'rb').read(); n = struct.unpack_from('<I', b)[0]; M = int(sys.argv[2]) if len(sys.argv) > 2 else 4; MS = 16369 * 128; CH = 2048
S = 8; acc = {}; noise = [0.0, 0]
runs = []; last = None
for k in range(n):
    w = struct.unpack_from('<IIIIiI', b, 16 + 64 * k); e = w[0] >> 8
    if last is None or e < last: runs.append([])
    runs[-1].append((e, w, struct.unpack_from('<40b', b, 16 + 64 * k + 24))); last = e
for r in runs:
    if len(r) < 300: continue
    fa = r[0][1][5] - 202035000; Pa = MS + fa / 2099.05 / 752 - 0.5405; start = r[0][1][1]
    # check the period of the extra channel against what the record says
    e, w, z = r[-1]; t = w[2]; p = round(((t - start) % 2**32 + round(e * MS / 2**32) * 2**32 * 0) / 1) if 0 else None
    for e, w, z in r[100:]:
        A = start + e * Pa; f = w[4]; P = MS + f / 2099.05 / 752; E = w[3] + 5 * CH
        # both as numbers of 32 bits: the true period nearest to A
        d = (E - A) % 2**32; k = round((d if d < 2**31 else d - 2**32) / P); best = None
        for q in range(-3000, 3001, 2048) if 0 else (0,):
            pass
        x = ((d if d < 2**31 else d - 2**32) - k * P) / CH
        for g in range(5):
            for l in range(4):
                v = z[8 * g + 2 * l] ** 2 + z[8 * g + 2 * l + 1] ** 2; u = 3 + g - x
                if abs(u) > 2.2: noise[0] += v; noise[1] += 1
                else:
                    a = acc.setdefault((e % M, l), {}).setdefault(int(u * S + 100.5) - 100, [0.0, 0]); a[0] += v; a[1] += 1
N = noise[0] / max(noise[1], 1); print(f'{len(runs)} runs, noise {N:.0f} from {noise[1]}')
for (m, l), h in sorted(acc.items()):
    s = [(u / S, a[0] / a[1] / N - 1) for u, a in sorted(h.items()) if a[1] > 30]; tot = sum(v for u, v in s if abs(u) < 1.6); c = sum(u * v for u, v in s if abs(u) < 1.6) / tot if tot else 0
    print(f'entry%{M}={m} value {l}: centre {c:+.2f} | ' + ' '.join(f'{v:4.1f}' for u, v in s if -1.5 <= u <= 1.5))

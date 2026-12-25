# SPDX-License-Identifier: MIT
"""usage: scan.py RECORDING.raw [SETTING...]  - noise correlation of the values of a position with each other and with the next position, for each setting of fw/scan.c and entry number mod 4"""
import struct, sys
b = open(sys.argv[1], 'rb').read(); n = struct.unpack_from('<I', b)[0]; want = [int(x) for x in sys.argv[2:]]; D = {}
for k in range(n):
    w, t = struct.unpack_from('<II', b, 16 + 96 * k); v = struct.unpack_from('<80b', b, 16 + 96 * k + 8); D.setdefault(w & 255, []).append((w >> 8, t, [complex(v[2 * i], v[2 * i + 1]) for i in range(40)]))
for s, l in sorted(D.items()):
    if want and s not in want: continue
    print(f'setting {s}: {len(l)} sums')
    for m in range(4):
        C = [[0.0] * 8 for _ in range(4)]; P = 1e-9; N = 0
        for e, t, z in l:
            if e % 4 != m: continue
            for g in range(9):
                for p in range(4):
                    P += abs(z[4 * g + p]) ** 2 / 4; N += 1
                    for q in range(8): C[p][q] += (z[4 * g + p] * z[4 * g + q].conjugate()).real
        print(f'   m={m} power {P / max(N, 1) * 4:5.0f}: ' + ' | '.join(' '.join('%3.0f' % (100 * C[p][q] / P) for q in range(4)) for p in range(4)) + '   next: ' + ' | '.join(' '.join('%3.0f' % (100 * C[p][q] / P) for q in range(4, 8)) for p in range(4)))

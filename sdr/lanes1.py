# SPDX-License-Identifier: MIT
"""usage: lanes1.py RECORDING.raw [MODULUS]  - noise correlation between the 4 values of a position and those of the next one, by entry number (sums of 1 ms, firmware built with -DAUX=...)"""
import struct, sys
b = open(sys.argv[1], 'rb').read(); n = struct.unpack_from('<I', b)[0]; M = int(sys.argv[2]) if len(sys.argv) > 2 else 4
C = [[[0.0] * 4 for _ in range(8)] for _ in range(M)]; P = [0.0] * M; cnt = [0] * M
for k in range(n):
    e = struct.unpack_from('<I', b, 16 + 64 * k)[0] >> 8; v = struct.unpack_from('<40b', b, 16 + 64 * k + 24); z = [complex(v[2 * i], v[2 * i + 1]) for i in range(20)]; m = e % M
    for g in range(4):
        for p in range(4):
            P[m] += abs(z[4 * g + p]) ** 2 / 4; cnt[m] += 1
            for q in range(8): C[m][q][p] += (z[4 * g + p] * z[4 * g + q].conjugate()).real
for m in range(M):
    print(f'm={m}: power {P[m] / cnt[m] * 4:.0f}')
    for p in range(4): print(f'   value {p}: same position ' + ' '.join('%5.2f' % (C[m][q][p] / P[m]) for q in range(4)) + '   next position ' + ' '.join('%5.2f' % (C[m][q][p] / P[m]) for q in range(4, 8)))

# SPDX-License-Identifier: MIT
"""usage: rates.py RECORDING.rec...  - does the code run like the carrier? Mean over all satellites of each system, from recordings of kgnss -r: code against carrier (m/s), corrections (m/s),
and their sum, which has to be 0"""
import struct, sys
C = 299792458; KT = 16.369e6; NCO = 16.369e6 / 2**35
for f in sys.argv[1:]:
    b = open(f, 'rb').read(); o = 0; buf = b''; per = {}; i = 0; res = {}
    while o + 16 <= len(b):
        n = struct.unpack_from('<I', b, o + 4)[0]; buf += b[o + 16:o + 16 + n] if b[o + 2] == 0 else b''; o += 16 + n
    while (i := buf.find(b'\xa0\xa3', i)) >= 0 and i + 8 <= len(buf):
        ln, pr, mid = struct.unpack_from('<HHH', buf, i + 2)
        if mid == 0x49 and ln < 4000:
            m = buf[i + 8:i + 8 + ln] + bytes(5600); clk = struct.unpack_from('<Q', m, 4)[0]
            for k in range(m[12]):
                r = m[16 + 116 * k:132 + 116 * k]
                if r[2] & 0x20: per.setdefault(r[0], []).append((clk + ((struct.unpack_from('<I', r, 4)[0] - (clk & 0xffffffff) + 2**31) % 2**32) - 2**31 + (r[8] & 127) / 128, struct.unpack_from('<I', r, 0x20)[0] * 20 + r[0x1e], struct.unpack_from('<i', r, 0x28)[0] / 1024, struct.unpack_from('<i', r, 0x18)[0]))
        i += 2
    for num, l in sorted(per.items()):
        s = 'GPS' if num < 33 else 'GLO' if num < 84 else 'BDS'; f0 = {'GPS': 1575.42e6, 'GLO': 1602e6 + (num - 77) * .5625e6, 'BDS': 1561.098e6}[s]; IF = {'GPS': 202035000, 'GLO': 202022620, 'BDS': 200198330}[s]
        T = Y = Z = 0
        for a, c in zip(l, l[1:]):                      # over the whole time, so that the noise of single seconds cancels
            dt = (c[0] - a[0]) / KT; y = (dt - (c[1] - a[1]) / 1000) * C - ((a[3] + c[3]) / 2 - IF) * NCO * C / f0 * dt; z = (c[2] - a[2]) * C / f0
            if .5 < dt < 1.5 and abs(y) < 60 and abs(z) < 60: T += dt; Y += y; Z += z
        if T > 25: res.setdefault(s, []).append((num, Y / T, Z / T, T))
    for s, v in res.items(): print(f.split('/')[-1], s, ' '.join('%d:%.2f/%.2f' % x[:3] for x in v), '| mean code %.2f corrections %.2f' % tuple(sum(x[k] * x[3] for x in v) / sum(x[3] for x in v) for k in (1, 2)))

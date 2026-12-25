# SPDX-License-Identifier: MIT
"""usage: shape.py RECORDING.bin...  - mean energy at the 40 code positions of each tracked satellite, from copies made with CHANMEM=SECONDS trace/run.sh"""
import struct, sys
acc = {}
for f in sys.argv[1:]:
    b = open(f, 'rb').read()
    for k in range(5):
        o = 0x40000 + 0x24000 * k
        if o + 0x24000 > len(b) or not struct.unpack_from('<I', b, o)[0]: continue
        mem, tab = b[o + 0x100:o + 0x22100], b[o + 0x22100:o + 0x23f00]
        for i in range(60):
            e = tab[0x170 + 76 * i:0x170 + 76 * (i + 1)]
            if len(e) < 76: break
            rec = struct.unpack_from('<I', e, 28)[0]
            if rec >> 20 != 0xc00 or e[1] < 3 or e[3] != 7: continue
            r = struct.unpack_from('<64I', mem, rec & 0xfffff); h = (r[3] >> 16) * 8; H = struct.unpack_from('<26I', mem, h)
            units, first = H[17] & 0xfff if 0 else r[35] & 0xffff, (r[2] & 0xffff) * 8
            n = ((r[32] >> 16) * 8 - first) // 88
            a = acc.setdefault(e[2], [[0] * 40, 0, 0, 0, 0, n])
            for j in range(n):
                v = struct.unpack_from('<88b', mem, first + 88 * j); z = [complex(v[2 * q], v[2 * q + 1]) for q in range(40)]
                if not any(v[:80]): continue
                a[1] += 1
                for q in range(40): a[0][q] += abs(z[q]) ** 2
                for g in range(10): s = z[4 * g:4 * g + 4]; a[2] += abs(sum(s)) ** 2; a[3] += sum(abs(x) ** 2 for x in s) / 4; a[4] += (s[0] * s[1].conjugate()).real
for sat, (e, m, s4, s1, c01, n) in sorted(acc.items()):
    print(f'satellite {sat}: {m} sums, {n} per ring; energy of the sum of 4 / of one: {s4 / s1:.1f}; neighbours correlate {c01 / s1:.2f}')
    print('   ' + ' '.join('%d' % (x / m) for x in e))

# SPDX-License-Identifier: MIT
"""usage: [KIND=n] sats.py RECORDING.bin [SATELLITE...]  - which satellite uses which record, in the copies made with CHANMEM=SECONDS trace/run.sh; with satellites: their records and tables"""
import os, struct, sys
b = open(sys.argv[1], 'rb').read(); want = [int(x) for x in sys.argv[2:]]; S = []; kind = int(os.environ['KIND']) if 'KIND' in os.environ else None
for k in range(5):
    o = 0x40000 + 0x24000 * k
    if o + 0x24000 <= len(b) and struct.unpack_from('<I', b, o)[0]: S.append((struct.unpack_from('<II', b, o), b[o + 0x100:o + 0x22100], b[o + 0x22100:o + 0x23f00]))
for (n, t), mem, tab in sorted(S, key=lambda s: s[0][0]):
    print(f'== copy {n} at tick {t:x}')
    for i in range(60):
        e = tab[0x170 + 76 * i:0x170 + 76 * (i + 1)]
        if len(e) < 76: break
        w = struct.unpack('<19I', e); rec = w[7]
        if rec >> 20 != 0xc00: continue
        r = struct.unpack_from('<64I', mem, rec & 0xfffff); sat = e[2]
        line = f'{i:2} rec {(rec & 0xfffff) >> 8:2} ' + f'sat {sat} kind {e[3]} state {e[1]} ' + e[4:28].hex(' ', 4) + ' | ' + ' '.join('%x' % x for x in w[7:19])
        if not want: print(line)
        elif sat in want and (kind is None or e[3] == kind):
            print(line)
            for j in range(0, 64, 8): print('     %02x: ' % (4 * j) + ' '.join('%08x' % x for x in r[j:j + 8]))

# SPDX-License-Identifier: MIT
"""usage: kinds.py RECORDING.bin...  - one example of a record for each system and kind of channel, with the header of its sums, from copies made with CHANMEM=SECONDS trace/run.sh"""
import struct, sys
seen = {}
for f in sys.argv[1:]:
    b = open(f, 'rb').read()
    for k in range(5):
        o = 0x40000 + 0x24000 * k
        if o + 0x24000 > len(b) or not struct.unpack_from('<I', b, o)[0]: continue
        mem, tab = b[o + 0x100:o + 0x22100], b[o + 0x22100:o + 0x23f00]
        for i in range(60):
            e = tab[0x170 + 76 * i:0x170 + 76 * (i + 1)]
            if len(e) < 76: break
            w = struct.unpack('<19I', e); rec = w[7]; sat, kind, st = e[2], e[3], e[1]
            if rec >> 20 != 0xc00 or st < 2: continue
            s = 'GPS' if sat < 33 else 'GLO' if 70 <= sat <= 83 else 'BDS' if 139 <= sat <= 175 else '?%d' % sat
            r = struct.unpack_from('<64I', mem, rec & 0xfffff)
            seen.setdefault((s, kind), []).append((f, k, sat, st, rec, w, r, mem))
for (s, kind), l in sorted(seen.items()):
    f, k, sat, st, rec, w, r, mem = l[-1]
    print(f'==== {s} kind {kind}: {len(l)} seen; satellite {sat} state {st} record {(rec & 0xfffff) >> 8} table {w[8]:x} {w[9]:x} {w[10]:x} {w[11]:x} {w[12]:x} word4 {w[4]:x} type {w[18]:x}')
    for j in range(0, 64, 8):
        if any(r[j:j + 8]): print('     %02x: ' % (4 * j) + ' '.join('%08x' % x for x in r[j:j + 8]))
    h = (r[3] >> 16) * 8 if kind == 7 else (r[2] & 0xffff) * 8 - 0x68
    for name, a in (('header before the sums', (r[2] & 0xffff) * 8 - 0x68), ('at the high half of 08', (r[2] >> 16) * 8)):
        if 0 <= a < 0x22000 - 0x68: print(f'   {name} {a:x}: ' + ' '.join('%x' % x for x in struct.unpack_from('<26I', mem, a)))

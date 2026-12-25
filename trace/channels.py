# SPDX-License-Identifier: MIT
"""usage: channels.py RECORDING.bin [SHOW]  - the channel records in the copies made with CHANMEM=SECONDS trace/run.sh"""
import struct, sys
b = open(sys.argv[1], 'rb').read(); show = int(sys.argv[2]) if len(sys.argv) > 2 else 4; S = []
for k in range(5):
    o = 0x40000 + 0x24000 * k
    if o + 0x24000 <= len(b) and struct.unpack_from('<I', b, o)[0]: S.append((struct.unpack_from('<II', b, o), b[o + 0x40:o + 0x80], b[o + 0x80:o + 0xc0], b[o + 0x100:o + 0x22100], b[o + 0x22100:o + 0x23f00]))
for (n, t), eng, ins, mem, tab in sorted(S, key=lambda s: s[0][0]):
    print(f'== copy {n} at tick {t:x}; engine', ' '.join('%x' % x for x in struct.unpack('<16I', eng)[:5]))
    seen = 0; done = set(); at = 0
    while at not in done and len(done) < 72:                # follow the links
        done.add(at); w = struct.unpack_from('<64I', mem, at); at2 = (w[0] & 0x7fff) * 8
        on = (w[5] & 1) and ((w[5] >> 16 ^ w[4]) & 1 or True)
        if w[5] | w[4]:
            print(f'  record {at >> 8:2} sem sw {w[4]:08x} hw {w[5]:08x} next {at2 >> 8}', end='')
            print()
            if seen < show:
                for i in range(0, 64, 8): print('     %02x: ' % (4 * i) + ' '.join('%08x' % x for x in w[i:i + 8]))
            seen += 1
        at = at2

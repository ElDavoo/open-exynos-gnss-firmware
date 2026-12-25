# SPDX-License-Identifier: MIT
"""usage: show.py TRACE.bin [FIRST [LAST]]"""
import struct, sys
b = open(sys.argv[1], 'rb').read(); n = min(struct.unpack_from('<I', b)[0], 65535); a = int(sys.argv[2]) if len(sys.argv) > 2 else 1; z = int(sys.argv[3]) if len(sys.argv) > 3 else n
u = struct.unpack_from('<4I', b); print(n, 'records' + (f', {u[3]} lost' if u[3] else ''))
for i in range(a, min(n, z) + 1):
    pc, w, v, c = struct.unpack_from('<4I', b, 16 * i)
    print(f'{i:6} {pc:06x} ' + (f'FAULT op/value {v:08x}' if w == 0xffffffff else f'{"rW"[w & 1]}{"h" if w & 2 else " "} {w & ~3:08x} {v:08x}') + f' t{c >> 16:04x}' + (f' x{(c & 0xffff) + 1}' if c & 0xffff else ''))

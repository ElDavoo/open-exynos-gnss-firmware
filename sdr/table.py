# SPDX-License-Identifier: MIT
"""usage: table.py LOG [WIDTH]  - the result tables of narrow searches (firmware built with -DPROBE), as rows of WIDTH values (default: number of frequencies)"""
import re, sys
T = {}; order = []
for l in open(sys.argv[1], errors='replace'):
    m = re.search(r'core: T G(\d+) part (\d+) \+(\d+): (.*)', l)
    if m:
        k = (m[1], m[2]); o = int(m[3])
        if o == 0: T[k] = b''; order.append(k)
        T[k] += b''.join(int(x, 16).to_bytes(4, 'little') for x in m[4].split())
        if (len(T[k])) >= 32 * (21 if int(m[1]) > 83 else 19): last = k
    if 'core: T G' in l and 'peaks' in l or 'true place' in l and order:
        print(l.split('core: ')[1].strip()[:230])
        if 'true place' in l and order:
            k = order[-1]; d = T[k]; w = int(sys.argv[2]) if len(sys.argv) > 2 else (21 if int(k[0]) > 83 else 19)
            for i in range(0, len(d), w): print('   %3d: ' % (i // w) + ' '.join('%3d' % x for x in d[i:i + w]))
            order = []

# SPDX-License-Identifier: MIT
"""usage: meanpos.py LOG...  - mean positions of logs against the mean of all, and the scatter in each; prints no coordinates"""
import math, re, sys
P = {}
for f in sys.argv[1:]:
    l = [tuple(map(float, m)) for m in re.findall(r'^ *([0-9.]+) POS ([-0-9.]+) ([-0-9.]+) ([-0-9.]+)', open(f, errors='replace').read(), re.M)]
    t0 = l[0][0] if l else 0; P[f] = (t0, [x[1:] for x in l if x[0] > t0 + 20])
al = [x for t, v in P.values() for x in v]; ref = [sum(x[k] for x in al) / len(al) for k in range(3)]; kx = 111320 * math.cos(math.radians(ref[0]))
for f, (t, v) in P.items():
    if not v: print(f, 'no positions'); continue
    e = [((x[1] - ref[1]) * kx, (x[0] - ref[0]) * 111132, x[2] - ref[2]) for x in v]; m = [sum(x[k] for x in e) / len(e) for k in range(3)]; s = sorted(math.hypot(x[0] - m[0], x[1] - m[1]) for x in e)
    print(f"{f.split('/')[-1]}: first {t:.0f} s, mean {m[0]:+.1f} E {m[1]:+.1f} N {m[2]:+.1f} U, scatter {s[len(s) // 2]:.1f} m ({len(e)})")

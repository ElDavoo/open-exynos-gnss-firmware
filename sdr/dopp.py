# SPDX-License-Identifier: MIT
"""usage: dopp.py RINEX.gz TRUTH HH:MM:SS PRN=F...   - UTC; F: frequency as the firmware logs it (clock error - Doppler, Hz). Shows the clock error that each satellite implies. Prints no position."""
import sys, datetime, math
sys.path.insert(0, '../gps/proto')
from fix import *
E = rinex(sys.argv[1]); lat, lon, h = (float(x) for x in open(sys.argv[2]).read().split()[:3]); X = ecef(lat, lon, h); hh, mm, ss = (int(x) for x in sys.argv[3].split(':'))
t = datetime.datetime.utcnow().replace(hour=hh, minute=mm, second=ss, microsecond=0); T = ((t - datetime.datetime(1980, 1, 6)).total_seconds() + 18) % 604800
def rng(prn, T): e = min(E[prn], key=lambda e: abs(half(T - e.toe))); p, c = sat(e, T); return np.linalg.norm(np.array(p) - X), p
for a in sys.argv[4:]:
    prn, f = a.split('='); prn = int(prn); r = (rng(prn, T + .5)[0] - rng(prn, T - .5)[0]); v = enu(X, rng(prn, T)[1]); el = math.degrees(math.asin(v[2] / np.linalg.norm(v)))
    # rotation of the Earth during the travel
    p = rng(prn, T)[1]; q = rng(prn, T + 1)[1]; vs = np.array(q) - np.array(p); sag = 7.2921151467e-5 / 299792458 * (vs[1] * X[0] - vs[0] * X[1])
    d = -(r + sag) / 0.190293673; print(f'G{prn}: elevation {el:.0f}, Doppler {d:.0f}, measured {f}, implied clock {float(f) + d:.0f} Hz')

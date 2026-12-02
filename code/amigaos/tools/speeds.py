#!/usr/bin/env python3
"""Averages the com_speeds lines of a log: speeds.py <log> [skip first N]"""
import re, sys
skip = int(sys.argv[2]) if len(sys.argv) > 2 else 5
rows = []
for l in open(sys.argv[1], encoding='latin1'):
    m = re.search(r'fr:(\d+) all:\s*(-?\d+) sv:\s*(-?\d+) ev:\s*(-?\d+) cl:\s*(-?\d+) gm:\s*(-?\d+) tr:\s*(-?\d+) pvs:\s*(-?\d+) rf:\s*(-?\d+) bk:\s*(-?\d+)', l)
    if m: rows.append([int(x) for x in m.groups()])
rows = rows[skip:]
n = len(rows)
if not n: sys.exit('no com_speeds lines')
a = [sum(r[i] for r in rows) / n for i in range(10)]
print('%d frames: all %.1f ms (%.1f fps)  sv %.1f  ev %.1f  cl %.1f  gm %.1f  rf %.1f  bk %.1f'
      % (n, a[1], 1000 / a[1], a[2], a[3], a[4], a[5], a[8], a[9]))

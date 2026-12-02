#!/usr/bin/env python
# Averages of com_speeds per block of a log: a block starts at an r_speeds
# line ("shdrs/srfs"), so a script can measure several settings in one run:
#   r_something 0 / wait 20 / r_speeds 1 / wait 4 / r_speeds 0 / com_speeds 1 / wait 120 / com_speeds 0 / ...
# The first 10 frames of a block are left out.   blocks.py <log>
import re
import sys

blocks = []
cur = None
for line in open(sys.argv[1], encoding='latin1'):
    if 'shdrs/srfs' in line:
        if cur is None or cur['f']:
            cur = {'h': line[20:60].strip(), 'f': []}
            blocks.append(cur)
        continue
    m = re.search(r'all:\s*(\d+).*?cl:\s*(\d+).*?gm:\s*(\d+).*?rf:\s*(\d+)\s+bk:\s*(\d+)', line)
    if m and cur:
        cur['f'].append([int(x) for x in m.groups()])
for b in blocks:
    f = b['f'][10:]
    n = len(f) or 1
    print(b['h'], len(f), 'all %.1f cl %.1f gm %.1f rf %.1f bk %.1f' % tuple(sum(x[i] for x in f) / n for i in range(5)))

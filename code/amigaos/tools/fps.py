#!/usr/bin/env python
# Real frames per second of the com_speeds blocks of a log (as blocks.py: a
# block starts at an r_speeds line). com_speeds' "all" leaves out part of the
# frame (the swap, the frame rate limit), so the frames are counted against
# the clock instead: logfile 2 stamps every line with the time in seconds,
# and the frame numbers between the first and the last change of the second
# give the rate over whole seconds.   fps.py <log>
import re
import sys
import time

blocks = []
cur = None
for line in open(sys.argv[1], encoding='latin1'):
    if 'shdrs/srfs' in line:
        if cur is None or cur['f']:
            cur = {'f': []}
            blocks.append(cur)
        continue
    m = re.match(r'(\d+-\d+-\d+ \d+:\d+:\d+) fr:\s*(\d+) all:\s*(\d+)', line)
    if m and cur is not None:
        t = time.mktime(time.strptime(m.group(1), '%Y-%m-%d %H:%M:%S'))
        cur['f'].append((t, int(m.group(2)), int(m.group(3))))
for b in blocks:
    f = b['f']
    ticks = [i for i in range(1, len(f)) if f[i][0] != f[i - 1][0]]
    if len(ticks) < 2:
        print('too short')
        continue
    a, z = ticks[0], ticks[-1]
    secs = f[z][0] - f[a][0]
    frames = f[z][1] - f[a][1]
    ms = sum(x[2] for x in f[10:]) / max(1, len(f) - 10)
    print('%.1f fps over %d s (%d frames), com_speeds all %.1f ms' % (frames / secs, secs, frames, ms))

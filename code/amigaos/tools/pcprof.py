#!/usr/bin/env python3
"""Profile by function from tools/pcsample.c's samples.

  pcprof.py <samples file> <nm -n output of the unstripped program> [top N]

Hunk 0 offsets are the text addresses nm gives. Functions are also summed
by module: the "game_" and "rd_" prefixes the Makefile gives the game
module and the renderer, the C library, the rest of the engine. PCs outside
the program are summed per 64 KB block (libraries, ROM)."""
import bisect, collections, sys

samples, nmfile = sys.argv[1], sys.argv[2]
top = int(sys.argv[3]) if len(sys.argv) > 3 else 40
syms = []
for line in open(nmfile):
    p = line.split()
    if len(p) >= 3 and p[1] in 'tTwW':  # 4 columns (with the object file) for static functions
        syms.append((int(p[0], 16), p[2]))
syms.sort()
addrs = [a for a, _ in syms]

func, outside, module = collections.Counter(), collections.Counter(), collections.Counter()
total = 0
for line in open(samples):
    if line.startswith('#'):
        print(line.strip()); continue
    p = line.split()
    if len(p) < 2: continue
    total += 1
    if p[0] == 'x':
        pc = int(p[1], 16)
        outside['%08x' % (pc & ~0xffff)] += 1
        module['outside the program'] += 1
        continue
    if p[0] != '0':
        func['hunk %s' % p[0]] += 1; module['other hunks'] += 1; continue
    off = int(p[1], 16)
    i = bisect.bisect_right(addrs, off) - 1
    name = syms[i][1] if i >= 0 else '?'
    func[name] += 1
    if name.startswith('_game_'): module['game module'] += 1
    elif name.startswith('_rd_'): module['renderer'] += 1
    else: module['engine + C library'] += 1

print('samples', total)
for k, v in module.most_common(): print('  %5.1f%%  %s' % (100.0 * v / total, k))
print('outside, by 64 KB block:')
for k, v in outside.most_common(8): print('  %5.1f%%  %s' % (100.0 * v / total, k))
print('functions:')
for k, v in func.most_common(top): print('  %5.1f%%  %s' % (100.0 * v / total, k))

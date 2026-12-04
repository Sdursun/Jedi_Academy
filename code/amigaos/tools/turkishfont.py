#!/usr/bin/env python3
"""
Adds the six Turkish letters that ISO-8859-9 (Latin-5) has in place of
Latin-1's Ð Ý Þ ð ý þ to one of Jedi Academy's fonts (the subtitles' is
"ergoec"): Ğ 0xD0, İ 0xDD, Ş 0xDE, ğ 0xF0, ı 0xFD, ş 0xFE. They are made of
the font's own letters (the text of the Turkish subtitles is Latin-5; ç ö ü
Ç Ö Ü are already there, Latin-1 and Latin-5 agree on them):

  ş Ş   s S plus the cedilla of ç Ç (the pixel difference of ç and c)
  ı     i without its dot
  İ     I with the dot of i above it
  ğ Ğ   g G with a breve: the font has no breve or caron, so the
        circumflex of î Î turned upside down

The new glyphs go into the empty rows at the bottom of the texture.

  turkishfont.py <base dir with assets1.pk3> <font name> <output dir>

writes <output dir>/fonts/<font>.trpatch for zz_turkish.pk3: not the font,
only the new glyphs and which of the font's own pixels make them up (the
game builds them when it loads the font, rd-common/tr_font.cpp), with
hashes of the font's files so it applies only to the font it was made from.
The pk3 carries nothing of the game.
"""

import io
import os
import struct
import sys
import zipfile

import numpy as np
from PIL import Image

base, font, outdir = sys.argv[1:4]

z = zipfile.ZipFile(os.path.join(base, 'assets1.pk3'))
dat = bytearray(z.read('fonts/%s.fontdat' % font))
img = Image.open(io.BytesIO(z.read('fonts/%s.tga' % font))).convert('RGBA')
W, H = img.size


def glyph(c):
    w, h, adv, off, bl, s, t, s2, t2 = struct.unpack_from('<hhhhiffff', dat, c * 28)
    x, y = round(s * W), round(t * H)
    return {'w': w, 'h': h, 'adv': adv, 'off': off, 'base': bl,
            'img': img.crop((x, y, x + w, y + h))}


def alpha_rows(im):
    """the rows of an image that have ink"""
    a = im.getchannel('A')
    return [any(a.getpixel((x, y)) for x in range(im.width)) for y in range(im.height)]


def diff(a, b):
    """pixels of a that b (same top-left, same baseline) does not have"""
    out = Image.new('RGBA', a['img'].size, (0, 0, 0, 0))
    for y in range(a['h']):
        for x in range(a['w']):
            p = a['img'].getpixel((x, y))
            by = y - a['base'] + b['base']
            q = b['img'].getpixel((x, by)) if 0 <= x < b['w'] and 0 <= by < b['h'] else (0, 0, 0, 0)
            if p[3] > q[3] + 40:
                out.putpixel((x, y), p)
    return out


def paste_max(dst, src, x, y):
    for sy in range(src.height):
        for sx in range(src.width):
            p = src.getpixel((sx, sy))
            if p[3] and 0 <= x + sx < dst.width and 0 <= y + sy < dst.height:
                q = dst.getpixel((x + sx, y + sy))
                if p[3] > q[3]:
                    dst.putpixel((x + sx, y + sy), p)


def ink_box(im):
    box = im.getchannel('A').getbbox()
    return box


def ink_rows(g):
    """first and last row with ink, relative to the baseline"""
    box = ink_box(g['img'])
    return box[1] - g['base'], box[3] - 1 - g['base']


def with_below(letter, accented, plain):
    """letter + the cedilla: the rows of accented below the lowest ink of
    plain, both on the same baseline. (A pixel difference of the two lost
    ergoec's 2-row cedilla, and in anewhope, whose ç is a smaller letter
    than its c, it took half the c along.)"""
    below = ink_rows(plain)[1]
    top = accented['base'] + below + 1
    part = accented['img'].crop((0, top, accented['w'], accented['h']))
    box = ink_box(part)
    abox, lbox = ink_box(accented['img']), ink_box(letter['img'])
    if box and box[3] - box[1] >= 2:
        mark = part.crop(box)
        mark_top = below + 1 + box[1]        # its first row, from the baseline
        # under the letter's ink as under the accented letter's ink
        dx = (box[0] + box[2]) / 2 - (abox[0] + abox[2]) / 2
    else:
        # ergoec: the ç's cedilla is mostly inside the letter, one row
        # shows below the c; a drawn hook reads better
        mark = drawn_cedilla(ink_colour(letter))
        mark_top = ink_rows(letter)[1] + 1
        dx = 0
    x = round((lbox[0] + lbox[2]) / 2 + dx - mark.width / 2)
    h = max(letter['h'], letter['base'] + mark_top + mark.height)
    w = max(letter['w'], x + mark.width)
    out = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    paste_max(out, letter['img'], 0, 0)
    paste_max(out, mark, max(0, x), letter['base'] + mark_top)
    return dict(letter, img=out, w=out.width, h=h)


def ink_colour(g):
    """the brightest pixel of a glyph, for drawn marks"""
    best = (255, 255, 255, 255)
    for y in range(g['h']):
        for x in range(g['w']):
            p = g['img'].getpixel((x, y))
            if p[3] == 255:
                return p
    return best


def drawn_breve(width, colour):
    """a breve when the font has no accent to turn upside down: a cup,
    3 rows"""
    w = max(4, width)
    im = Image.new('RGBA', (w, 3), (0, 0, 0, 0))
    for y in range(2):
        im.putpixel((0, y), colour)
        im.putpixel((w - 1, y), colour)
    for x in range(1, w - 1):
        im.putpixel((x, 2), colour)
    return im


def drawn_cedilla(colour):
    """a cedilla, 2 x 2: a stem and the hook to the left"""
    im = Image.new('RGBA', (2, 2), (0, 0, 0, 0))
    im.putpixel((1, 0), colour)
    im.putpixel((0, 1), colour)
    im.putpixel((1, 1), colour)
    return im


def left_dot(accented, plain):
    """one dot of an umlaut: the dot of İ for fonts whose i has none
    (anewhope: only capitals). The umlaut is the ink at the top of Ö down
    to the first empty row (in anewhope the O of Ö is a smaller letter,
    so the dots do not stand above the O's height)."""
    a = accented['img'].getchannel('A')
    rows = [any(a.getpixel((x, y)) for x in range(accented['w'])) for y in range(accented['h'])]
    first = rows.index(True)
    end = first
    while end < len(rows) and rows[end]:
        end += 1
    mark = accented['img'].crop((0, first, accented['w'], end))
    mark = mark.crop(ink_box(mark))
    a = mark.getchannel('A')
    cols = [any(a.getpixel((x, y)) for y in range(mark.height)) for x in range(mark.width)]
    end = cols.index(False) if False in cols else mark.width
    dot = mark.crop((0, 0, end, mark.height))
    return dot.crop(ink_box(dot))


def with_above(letter, mark, gap=1):
    """letter with mark centred above it, gap rows apart"""
    extra = mark.height + gap
    out = Image.new('RGBA', (max(letter['w'], mark.width), letter['h'] + extra), (0, 0, 0, 0))
    paste_max(out, letter['img'], (out.width - letter['w']) // 2, extra)
    paste_max(out, mark, (out.width - mark.width) // 2, 0)
    return dict(letter, img=out, w=out.width, h=out.height, base=letter['base'] + extra)


def mark_above(accented, plain):
    """the rows of accented above the top of plain (both on the same
    baseline): its accent, cropped to the ink"""
    rows = accented['base'] - plain['base']
    if rows <= 0:
        return Image.new('RGBA', (1, 1), (0, 0, 0, 0)), 0
    part = accented['img'].crop((0, 0, accented['w'], rows))
    box = ink_box(part)
    if not box:
        return Image.new('RGBA', (1, 1), (0, 0, 0, 0)), rows
    return part.crop(box), rows


g = {c: glyph(c) for c in (0x47, 0x67, 0x53, 0x73, 0x49, 0x69, 0x43, 0x63, 0xC7, 0xE7, 0xCE, 0xEE,
                           0x4F, 0xD6)}
colour = ink_colour(g[0x49])

new = {}
# ş Ş
new[0xFE] = with_below(g[0x73], g[0xE7], g[0x63])
new[0xDE] = with_below(g[0x53], g[0xC7], g[0x43])
# ı: i without the dot (the rows above the x-height, which c gives)
dot, rows = mark_above(g[0x69], g[0x63])
dotless = g[0x69]['img'].copy()
for y in range(rows):
    for x in range(dotless.width):
        dotless.putpixel((x, y), (0, 0, 0, 0))
new[0xFD] = dict(g[0x69], img=dotless)
# İ: I with the dot of i, or of Ö when the i has none
if dot.height < 1 or not ink_box(dot):
    dot = left_dot(g[0xD6], g[0x4F])
new[0xDD] = with_above(g[0x49], dot, gap=1)
# ğ Ğ: the circumflex of î Î upside down, or a drawn breve when the
# font's accent is too flat to read (anewhope: 1 row)
lc, _ = mark_above(g[0xEE], g[0x63])
uc, _ = mark_above(g[0xCE], g[0x49])
for letter, mark, code in ((g[0x67], lc, 0xF0), (g[0x47], uc, 0xD0)):
    if mark.height < 2 or not ink_box(mark):
        box = ink_box(letter['img'])
        mark = drawn_breve(round((box[2] - box[0]) * 0.5), colour)
    else:
        mark = mark.transpose(Image.FLIP_TOP_BOTTOM)
    new[code] = with_above(letter, mark, gap=1)

# into the free rows at the bottom of the texture
orig = img.copy()
used = 0
for c in range(256):
    w, h, adv, off, bl, s, t, s2, t2 = struct.unpack_from('<hhhhiffff', dat, c * 28)
    if w and c not in new:
        used = max(used, round(t2 * H))
x, y = 0, used + 2
rowh = 0
glyphs = []
for c in sorted(new):
    n = new[c]
    if x + n['w'] > W:
        x, y = 0, y + rowh + 2
        rowh = 0
    if y + n['h'] > H:
        sys.exit('no room in the texture')
    img.paste(Image.new('RGBA', (n['w'], n['h']), (0, 0, 0, 0)), (x, y))
    paste_max(img, n['img'], x, y)
    glyphs.append((c, n['w'], n['h'], n['adv'], n['off'], n['base'], x, y))
    print('0x%02X: %dx%d, base %d, at %d,%d' % (c, n['w'], n['h'], n['base'], x, y))
    x += n['w'] + 4
    rowh = max(rowh, n['h'])

# The patch: no pixels of the game, only where to copy them from. Every
# pixel of the new letters is a pixel of the font's own (the letters are
# made of its letters and accents; the drawn marks use its ink colour), so
# each run of them is copied from a run of equal pixels elsewhere in the
# texture, outside the new glyphs' boxes.
O = np.asarray(orig, dtype=np.uint8).copy()
F = np.asarray(img, dtype=np.uint8)
Ov = O.view('<u4')[:, :, 0]
Fv = F.view('<u4')[:, :, 0]
inbox = np.zeros((H, W), bool)
for c, w, h, adv, off, bl, gx, gy in glyphs:
    inbox[gy:gy + h, gx:gx + w] = True
where = {}
for (sy, sx) in zip(*np.nonzero((O[:, :, 3] > 0) & ~inbox)):
    where.setdefault(int(Ov[sy, sx]), []).append((int(sx), int(sy)))
copies = []
for c, w, h, adv, off, bl, gx, gy in glyphs:
    for dy in range(gy, gy + h):
        dx = gx
        while dx < gx + w:
            v = int(Fv[dy, dx])
            if not F[dy, dx, 3]:
                dx += 1
                continue
            best = None
            for sx, sy in where.get(v, ()):
                n = 0
                while (dx + n < gx + w and sx + n < W and F[dy, dx + n, 3]
                       and Ov[sy, sx + n] == Fv[dy, dx + n] and not inbox[sy, sx + n]):
                    n += 1
                if not best or n > best[2]:
                    best = (sx, sy, n)
                    if dx + n >= gx + w or not F[dy, dx + n, 3]:
                        break
            if not best:
                sys.exit('0x%02X: pixel %08X is not in the font' % (c, v))
            copies.append((dx, dy, best[0], best[1], best[2]))
            dx += best[2]

# what the game will do with it, to check
T = O.copy()
for c, w, h, adv, off, bl, gx, gy in glyphs:
    T[gy:gy + h, gx:gx + w] = 0
for dx, dy, sx, sy, n in copies:
    T[dy, dx:dx + n] = T[sy, sx:sx + n]
if not np.array_equal(T, F):
    sys.exit('the patch does not give the same texture')


def fnv(b):
    h = 2166136261
    for x in b:
        h = ((h ^ x) * 16777619) & 0xffffffff
    return h


os.makedirs(os.path.join(outdir, 'fonts'), exist_ok=True)
with open(os.path.join(outdir, 'fonts', font + '.trpatch'), 'w', newline='\n') as f:
    f.write('trpatch 1\n')
    f.write('fontdat %08x image %08x %d %d\n' % (fnv(z.read('fonts/%s.fontdat' % font)),
                                                fnv(O.tobytes()), W, H))
    for gl in glyphs:
        f.write('glyph %d %d %d %d %d %d %d %d\n' % gl)
    for cp in copies:
        f.write('copy %d %d %d %d %d\n' % cp)
    f.write('end\n')
print('%s: %d glyphs, %d copies' % (font, len(glyphs), len(copies)))

# a preview, 4x
prev = Image.new('RGBA', (sum(n['w'] + 4 for n in new.values()) * 4, 24 * 4), (40, 40, 40, 255))
px = 0
for c in sorted(new):
    n = new[c]
    big = n['img'].resize((n['w'] * 4, n['h'] * 4), Image.NEAREST)
    prev.alpha_composite(big, (px, (20 - n['base']) * 4))
    px += (n['w'] + 4) * 4
prev.save(os.path.join(outdir, font + '_turkish_preview.png'))

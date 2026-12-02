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

writes <output dir>/fonts/<font>.tga and .fontdat, for a pk3 that sorts
after the game's (zz_turkish.pk3).
"""

import io
import os
import struct
import sys
import zipfile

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


def with_below(letter, accented, plain):
    """letter + what accented has below plain's baseline (the cedilla)"""
    mark = diff(accented, plain)
    box = ink_box(mark)
    mark = mark.crop(box)
    # the mark's rows relative to the baseline, its centre to the letter's
    mark_top = box[1] - accented['base']
    h = max(letter['h'], letter['base'] + mark_top + mark.height)
    out = Image.new('RGBA', (max(letter['w'], mark.width), h), (0, 0, 0, 0))
    paste_max(out, letter['img'], 0, 0)
    cx = (box[0] + box[2]) / 2 - accented['w'] / 2 + letter['w'] / 2
    paste_max(out, mark, round(cx - mark.width / 2), letter['base'] + mark_top)
    return dict(letter, img=out, w=out.width, h=h)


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
    part = accented['img'].crop((0, 0, accented['w'], rows))
    return part.crop(ink_box(part)), rows


g = {c: glyph(c) for c in (0x47, 0x67, 0x53, 0x73, 0x49, 0x69, 0x43, 0x63, 0xC7, 0xE7, 0xCE, 0xEE)}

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
# İ: I with the dot of i
new[0xDD] = with_above(g[0x49], dot, gap=1)
# ğ Ğ: the circumflex of î Î upside down
lc, _ = mark_above(g[0xEE], g[0x63])
uc, _ = mark_above(g[0xCE], g[0x49])
new[0xF0] = with_above(g[0x67], lc.transpose(Image.FLIP_TOP_BOTTOM), gap=1)
new[0xD0] = with_above(g[0x47], uc.transpose(Image.FLIP_TOP_BOTTOM), gap=1)

# into the free rows at the bottom of the texture
used = 0
for c in range(256):
    w, h, adv, off, bl, s, t, s2, t2 = struct.unpack_from('<hhhhiffff', dat, c * 28)
    if w and c not in new:
        used = max(used, round(t2 * H))
x, y = 0, used + 2
rowh = 0
for c in sorted(new):
    n = new[c]
    if x + n['w'] > W:
        x, y = 0, y + rowh + 2
        rowh = 0
    if y + n['h'] > H:
        sys.exit('no room in the texture')
    img.paste(Image.new('RGBA', (n['w'], n['h']), (0, 0, 0, 0)), (x, y))
    paste_max(img, n['img'], x, y)
    struct.pack_into('<hhhhiffff', dat, c * 28, n['w'], n['h'], n['adv'], n['off'], n['base'],
                     x / W, y / H, (x + n['w']) / W, (y + n['h']) / H)
    print('0x%02X: %dx%d, base %d, at %d,%d' % (c, n['w'], n['h'], n['base'], x, y))
    x += n['w'] + 4
    rowh = max(rowh, n['h'])

os.makedirs(os.path.join(outdir, 'fonts'), exist_ok=True)
img.save(os.path.join(outdir, 'fonts', font + '.tga'))
open(os.path.join(outdir, 'fonts', font + '.fontdat'), 'wb').write(dat)

# a preview, 4x
prev = Image.new('RGBA', (sum(n['w'] + 4 for n in new.values()) * 4, 24 * 4), (40, 40, 40, 255))
px = 0
for c in sorted(new):
    n = new[c]
    big = n['img'].resize((n['w'] * 4, n['h'] * 4), Image.NEAREST)
    prev.alpha_composite(big, (px, (20 - n['base']) * 4))
    px += (n['w'] + 4) * 4
prev.save(os.path.join(outdir, font + '_turkish_preview.png'))

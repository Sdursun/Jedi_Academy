#!/usr/bin/env python3
"""
Makes the Workbench icons of the Jedi Academy port: a 64x64 GlowIcon with 32
colours (OS 3.5 and newer) and the same picture in 4 colours as the classic
image for older Workbenches. The picture, a lit lightsaber, is drawn here, so
the icons can be made again and changed. Needs Pillow. The icon writer comes
from the iortcw port (amigaos/tools/mkicon.py); here it also makes drawers.

  python3 mkicon.py tool <out.info> <blade> [--stack N] [--preview p.png]
  python3 mkicon.py drawer <out.info> <blade> [--preview p.png]

<blade>: blue, green or red. A drawer icon belongs next to the drawer
(Games:JA_Pistorm.info for Games:JA_Pistorm).
"""
import struct
import sys

from PIL import Image, ImageDraw, ImageFilter

SIZE = 64
SCALE = 4                       # drawn at 256x256, then scaled down
COLOURS = 32                    # with the transparent colour 0

BLADES = {
    "blue":  ((40, 110, 255), (170, 215, 255)),
    "green": ((30, 200, 60), (180, 255, 170)),
    "red":   ((230, 30, 30), (255, 180, 160)),
}


def draw(blade, drawer):
    S = SIZE * SCALE
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    glow, core = BLADES[blade]

    def P(x, y):
        return (x * SCALE, y * SCALE)

    if drawer:
        # a plain folder behind the saber
        d.rounded_rectangle([P(3, 16), P(61, 58)], radius=3 * SCALE, fill=(196, 150, 72, 255))
        d.rounded_rectangle([P(3, 12), P(26, 20)], radius=2 * SCALE, fill=(196, 150, 72, 255))
        d.rounded_rectangle([P(3, 22), P(61, 58)], radius=3 * SCALE, fill=(226, 184, 98, 255))
        d.line([P(5, 24), P(59, 24)], fill=(244, 212, 140, 255), width=SCALE)

    # the blade, from the hilt at the bottom left to the top right: a soft
    # glow, then the bright core
    x0, y0, x1, y1 = 20, 44, 58, 6
    halo = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    hd = ImageDraw.Draw(halo)
    hd.line([P(x0, y0), P(x1, y1)], fill=glow + (255,), width=9 * SCALE)
    halo = halo.filter(ImageFilter.GaussianBlur(2.2 * SCALE))
    img.alpha_composite(halo)
    d.line([P(x0, y0), P(x1, y1)], fill=glow + (255,), width=5 * SCALE)
    d.line([P(x0, y0), P(x1, y1)], fill=core + (255,), width=3 * SCALE)
    d.ellipse([P(x1 - 2.5, y1 - 2.5), P(x1 + 2.5, y1 + 2.5)], fill=core + (255,))

    # the hilt: grey metal with dark grip rings and an emitter
    hx0, hy0, hx1, hy1 = 6, 58, 21, 43
    d.line([P(hx0, hy0), P(hx1, hy1)], fill=(150, 152, 158, 255), width=7 * SCALE)
    d.line([P(hx0 + 0.6, hy0 - 1.4), P(hx1 + 0.6, hy1 - 1.4)], fill=(206, 208, 214, 255), width=2 * SCALE)
    for t in (0.25, 0.40, 0.55):
        cx, cy = hx0 + (hx1 - hx0) * t, hy0 + (hy1 - hy0) * t
        d.line([P(cx - 2.6, cy - 2.6), P(cx + 2.6, cy + 2.6)], fill=(40, 40, 46, 255), width=SCALE + SCALE // 2)
    d.line([P(hx1 - 1.5, hy1 + 1.5), P(hx1 + 1, hy1 - 1)], fill=(70, 72, 80, 255), width=9 * SCALE)
    d.rectangle([P(10, 51), P(12.5, 53.5)], fill=(200, 40, 30, 255))     # the switch

    # outline: a dark edge around everything, so it reads on any backdrop
    alpha = img.split()[3].point(lambda a: 255 if a >= 128 else 0)
    edge = alpha.filter(ImageFilter.MaxFilter(SCALE * 2 + 1))
    outline = Image.new("RGBA", (S, S), (16, 16, 24, 255))
    out = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    out.paste(outline, (0, 0), edge)
    out.alpha_composite(img)

    small = out.resize((SIZE, SIZE), Image.LANCZOS)
    # hard transparency: icons have one transparent colour, no alpha
    px = small.load()
    for y in range(SIZE):
        for x in range(SIZE):
            rr, gg, bb, aa = px[x, y]
            px[x, y] = (rr, gg, bb, 255) if aa >= 128 else (0, 0, 0, 0)
    return small


def quantize(img, colours):
    """Palette image: index 0 transparent, 1..colours-1 the picture."""
    rgb = Image.new("RGB", img.size, (0, 0, 0))
    rgb.paste(img, (0, 0), img)
    mask = [img.getpixel((x, y))[3] for y in range(SIZE) for x in range(SIZE)]
    q = rgb.quantize(colours - 1, method=Image.MEDIANCUT, dither=Image.NONE)
    pal = q.getpalette()[:3 * (colours - 1)]
    idx = [(q.getpixel((x, y)) + 1) if mask[y * SIZE + x] else 0 for y in range(SIZE) for x in range(SIZE)]
    palette = [(0, 0, 0)] + [tuple(pal[i:i + 3]) for i in range(0, len(pal), 3)]
    while len(palette) < colours:
        palette.append((0, 0, 0))
    return idx, palette


def rle(values, depth):
    """GlowIcon RLE: a bit stream of 8 bit control codes and depth bit values,
    ByteRun1 style (0..127: n+1 literals, 129..255: repeat 257-n times)."""
    bits = []

    def put(v, n):
        for i in range(n - 1, -1, -1):
            bits.append((v >> i) & 1)

    i = 0
    n = len(values)
    while i < n:
        run = 1
        while i + run < n and run < 128 and values[i + run] == values[i]:
            run += 1
        if run >= 3:
            put(257 - run, 8)
            put(values[i], depth)
            i += run
            continue
        j = i
        lit = []
        while j < n and len(lit) < 128:
            if j + 2 < n and values[j] == values[j + 1] == values[j + 2]:
                break
            lit.append(values[j])
            j += 1
        put(len(lit) - 1, 8)
        for v in lit:
            put(v, depth)
        i = j
    while len(bits) % 8:
        bits.append(0)
    return bytes(int("".join(map(str, bits[k:k + 8])), 2) for k in range(0, len(bits), 8))


def chunk(name, data):
    out = name + struct.pack(">I", len(data)) + data
    if len(data) & 1:
        out += b"\0"
    return out


def glowicon(idx, palette):
    depth = max(1, (len(palette) - 1).bit_length())
    face = struct.pack(">BBBBH", SIZE - 1, SIZE - 1, 0, 0x11, len(palette) * 3 - 1)
    image = rle(idx, depth)
    pal = b"".join(struct.pack("BBB", *c) for c in palette)
    imag = struct.pack(">BBBBBBHH",
                       0,                   # transparent colour
                       len(palette) - 1,    # colours - 1
                       3,                   # transparent colour and palette present
                       1,                   # image: RLE
                       0,                   # palette: uncompressed
                       depth,
                       len(image) - 1,
                       len(pal) - 1) + image + pal
    body = b"ICON" + chunk(b"FACE", face) + chunk(b"IMAG", imag)
    return b"FORM" + struct.pack(">I", len(body)) + body


def planar(img):
    """The classic 4 colour image (Workbench grey, black, white, blue)."""
    wb = [(170, 170, 170), (0, 0, 0), (255, 255, 255), (102, 136, 187)]
    rgb = Image.new("RGB", img.size, wb[0])
    rgb.paste(img, (0, 0), img)
    pal = Image.new("P", (1, 1))
    pal.putpalette([c for col in wb for c in col] + [0] * (768 - 12))
    q = rgb.quantize(palette=pal, dither=Image.FLOYDSTEINBERG)
    row = ((SIZE + 15) // 16) * 2
    planes = []
    for p in range(2):
        data = bytearray(row * SIZE)
        for y in range(SIZE):
            for x in range(SIZE):
                if img.getpixel((x, y))[3] and (q.getpixel((x, y)) >> p) & 1:
                    data[y * row + x // 8] |= 0x80 >> (x % 8)
        planes.append(bytes(data))
    return b"".join(planes)


def diskobject(classic, form, drawer, stack):
    WBDRAWER, WBTOOL = 2, 3
    gadget = struct.pack(">IhhhhHHHIIIIIHI",
                         0, 0, 0, SIZE, SIZE + 1,
                         0x0004,            # GFLG_GADGIMAGE, complement when selected
                         0x0003,            # RELVERIFY | GADGIMMEDIATE
                         0x0001,            # BOOLGADGET
                         1, 0,              # GadgetRender present, no SelectRender
                         0, 0, 0, 0,
                         1)                 # UserData: revision 1 (OS 2.x icon)
    do = struct.pack(">HH", 0xE310, 1) + gadget + struct.pack(">BBIIiiIII",
                     WBDRAWER if drawer else WBTOOL, 0,
                     0,                     # no default tool
                     0,                     # no tool types
                     -0x80000000, -0x80000000,  # NO_ICON_POSITION
                     1 if drawer else 0,    # DrawerData follows
                     0,
                     0 if drawer else stack)
    dd = b""
    if drawer:
        # the drawer's window (struct NewWindow) and its scroll position;
        # Workbench opens it at this place and size the first time
        dd = struct.pack(">hhhhBBIIIIIIIhhHHH",
                         80, 40, 420, 200,  # left, top, width, height
                         255, 255,          # detail and block pen: default
                         0, 0, 0, 0, 0, 0, 0,
                         0, 0, 0xFFFF, 0xFFFF, 1) + struct.pack(">ii", 0, 0)
    image = struct.pack(">hhhhhIBBI", 0, 0, SIZE, SIZE, 2, 1, 3, 0, 0) + classic
    # OS 2.x drawers: dd_Flags (0: Workbench default, icons) and dd_ViewModes
    dd2 = struct.pack(">IH", 0, 0) if drawer else b""
    return do + dd + image + dd2 + form


def main():
    argv = sys.argv[1:]
    kind, out, blade = argv[0], argv[1], argv[2]
    stack, preview = 4 * 1024 * 1024, None
    rest = argv[3:]
    while rest:
        a = rest.pop(0)
        if a == "--stack":
            stack = int(rest.pop(0))
        elif a == "--preview":
            preview = rest.pop(0)
    drawer = kind == "drawer"
    img = draw(blade, drawer)
    idx, palette = quantize(img, COLOURS)
    data = diskobject(planar(img), glowicon(idx, palette), drawer, stack)
    with open(out, "wb") as f:
        f.write(data)
    if preview:
        prev = Image.new("RGB", (SIZE, SIZE))
        prev.putdata([palette[i] if i else (170, 170, 170) for i in idx])
        prev.resize((SIZE * 4, SIZE * 4), Image.NEAREST).save(preview)
    print("%s: %s, %d bytes, %d colours" % (out, kind, len(data), len(palette)))


if __name__ == "__main__":
    main()

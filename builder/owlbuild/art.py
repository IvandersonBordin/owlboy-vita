"""LiveArea pictures (icon0.png, bg.png, startup.png) drawn from the player's own Textures folder, with the standard library only (no Pillow, no
font files: the few words are drawn with a small pixel font that ships here). Same layout as tools/vita_art.py. The output holds the game's
pixels: it stays on the player's computer.

draw(textures_dir, sce_sys_dir): needs Pack-header.pak and Pack-body.pak in textures_dir.
"""
import os, struct, zlib


# ---- the game's pack ----------------------------------------------------------------------------------------------------------------

def _lz4_block(s, size):
    out = bytearray(); i = 0; n = len(s)
    while i < n:
        token = s[i]; i += 1; k = token >> 4
        if k == 15:
            while True:
                c = s[i]; i += 1; k += c
                if c != 255: break
        out += s[i:i + k]; i += k
        if i >= n: break
        back = s[i] | s[i + 1] << 8; i += 2; k = token & 15
        if k == 15:
            while True:
                c = s[i]; i += 1; k += c
                if c != 255: break
        k += 4; at = len(out) - back
        while k:
            part = out[at:at + k]; out += part; at += len(part); k -= len(part)
    if len(out) != size: raise ValueError("bad LZ4 block")
    return bytes(out)


def _unpickle(b):
    """K4os LZ4 pickle: a flag byte, the size difference (0, 1, 2 or 4 bytes), one LZ4 block."""
    n = (b[0] >> 6) & 3; n = 4 if n == 3 else n; extra = int.from_bytes(b[1:1 + n], "little")
    if not n: return bytes(b[1:])
    s = b[1 + n:]
    return _lz4_block(s, len(s) + extra)


class Pack:
    def __init__(self, folder):
        with open(os.path.join(folder, "Pack-header.pak"), "rb") as f: d = f.read()
        self.body = os.path.join(folder, "Pack-body.pak"); n, = struct.unpack_from("<i", d, 8); i = 12; self.found = {}
        for _ in range(n):
            k, = struct.unpack_from("<i", d, i); name = d[i + 4:i + 4 + k].decode("latin1"); i += 4 + k
            self.found[name] = struct.unpack_from("<iiii", d, i); i += 16

    def picture(self, name):
        length, w, h, start = self.found[name]
        with open(self.body, "rb") as f: f.seek(start); raw = _unpickle(f.read(length))
        return Image(w, h, bytearray(raw[:w * h * 4]))


# ---- a small RGBA image ------------------------------------------------------------------------------------------------------------

class Image:
    def __init__(self, w, h, data=None, fill=(0, 0, 0, 0)):
        self.w, self.h = w, h
        self.d = data if data is not None else bytearray(bytes(fill) * (w * h))

    def bbox(self):
        x0, y0, x1, y1 = self.w, self.h, -1, -1
        for y in range(self.h):
            row = self.d[y * self.w * 4:(y + 1) * self.w * 4]
            xs = [x for x in range(self.w) if row[x * 4 + 3]]
            if xs: x0 = min(x0, xs[0]); x1 = max(x1, xs[-1]); y0 = min(y0, y); y1 = y
        return (x0, y0, x1 + 1, y1 + 1)

    def crop(self, box):
        x0, y0, x1, y1 = box; o = Image(x1 - x0, y1 - y0)
        for y in range(y0, y1):
            if 0 <= y < self.h:
                a, b = max(x0, 0), min(x1, self.w)
                if a < b: o.d[((y - y0) * o.w + (a - x0)) * 4:((y - y0) * o.w + (b - x0)) * 4] = self.d[(y * self.w + a) * 4:(y * self.w + b) * 4]
        return o

    def nearest(self, n):
        o = Image(self.w * n, self.h * n)
        for y in range(self.h):
            row = bytearray()
            for x in range(self.w): row += self.d[(y * self.w + x) * 4:(y * self.w + x) * 4 + 4] * n
            for k in range(n): o.d[(y * n + k) * o.w * 4:(y * n + k + 1) * o.w * 4] = row
        return o

    def resize_area(self, w, h):
        """Shrinks by averaging (premultiplied) the source pixels under each new pixel."""
        o = Image(w, h); sx, sy = self.w / w, self.h / h
        for y in range(h):
            ya, yb = int(y * sy), max(int(y * sy) + 1, int((y + 1) * sy))
            for x in range(w):
                xa, xb = int(x * sx), max(int(x * sx) + 1, int((x + 1) * sx)); r = g = b = a = n = 0
                for yy in range(ya, min(yb, self.h)):
                    for xx in range(xa, min(xb, self.w)):
                        i = (yy * self.w + xx) * 4; al = self.d[i + 3]; r += self.d[i] * al; g += self.d[i + 1] * al; b += self.d[i + 2] * al; a += al; n += 1
                if a: o.d[(y * w + x) * 4:(y * w + x) * 4 + 4] = bytes((r // a, g // a, b // a, a // n))
        return o

    def over(self, top, x0, y0):
        """Puts `top` over this image at (x0, y0) (source-over)."""
        for y in range(top.h):
            yy = y + y0
            if not 0 <= yy < self.h: continue
            for x in range(top.w):
                xx = x + x0
                if not 0 <= xx < self.w: continue
                s = (y * top.w + x) * 4; a = top.d[s + 3]
                if not a: continue
                i = (yy * self.w + xx) * 4
                if a == 255: self.d[i:i + 4] = top.d[s:s + 4]; continue
                da = self.d[i + 3]; oa = a + da * (255 - a) // 255
                for k in range(3): self.d[i + k] = (top.d[s + k] * a + self.d[i + k] * da * (255 - a) // 255) // oa
                self.d[i + 3] = oa

    def rgb(self):
        return [tuple(self.d[i:i + 3]) for i in range(0, len(self.d), 4)]


# ---- text: 5x7 pixel font, capitals only ------------------------------------------------------------------------------------------

_FONT = {
    "A": "01110 10001 10001 11111 10001 10001 10001", "B": "11110 10001 10001 11110 10001 10001 11110",
    "C": "01110 10001 10000 10000 10000 10001 01110", "D": "11110 10001 10001 10001 10001 10001 11110",
    "E": "11111 10000 10000 11110 10000 10000 11111", "F": "11111 10000 10000 11110 10000 10000 10000",
    "G": "01110 10001 10000 10111 10001 10001 01111", "H": "10001 10001 10001 11111 10001 10001 10001",
    "I": "01110 00100 00100 00100 00100 00100 01110", "J": "00111 00010 00010 00010 00010 10010 01100",
    "K": "10001 10010 10100 11000 10100 10010 10001", "L": "10000 10000 10000 10000 10000 10000 11111",
    "M": "10001 11011 10101 10101 10001 10001 10001", "N": "10001 10001 11001 10101 10011 10001 10001",
    "O": "01110 10001 10001 10001 10001 10001 01110", "P": "11110 10001 10001 11110 10000 10000 10000",
    "Q": "01110 10001 10001 10001 10101 10010 01101", "R": "11110 10001 10001 11110 10100 10010 10001",
    "S": "01111 10000 10000 01110 00001 00001 11110", "T": "11111 00100 00100 00100 00100 00100 00100",
    "U": "10001 10001 10001 10001 10001 10001 01110", "V": "10001 10001 10001 10001 10001 01010 00100",
    "W": "10001 10001 10001 10101 10101 10101 01010", "X": "10001 10001 01010 00100 01010 10001 10001",
    "Y": "10001 10001 01010 00100 00100 00100 00100", "Z": "11111 00001 00010 00100 01000 10000 11111",
    ":": "00000 00100 00100 00000 00100 00100 00000", " ": "00000 00000 00000 00000 00000 00000 00000",
}


def text(im, cx, cy, s, scale, colour, outline=(30, 22, 14, 255), anchor="mm"):
    """Draws capitals centred on (cx, cy) (anchor 'mm') or with the right end on cx (anchor 'rs', cy is the baseline)."""
    s = s.upper(); width = len(s) * 6 * scale - scale; height = 7 * scale
    x0 = cx - width // 2 if anchor == "mm" else cx - width
    y0 = cy - height // 2 if anchor == "mm" else cy - height
    on = set()
    for i, ch in enumerate(s):
        for y, row in enumerate(_FONT[ch].split()):
            for x, bit in enumerate(row):
                if bit == "1":
                    for dy in range(scale):
                        for dx in range(scale): on.add((x0 + (i * 6 + x) * scale + dx, y0 + y * scale + dy))
    ring = {(x + dx, y + dy) for (x, y) in on for dx in (-1, 0, 1) for dy in (-1, 0, 1)} - on
    for pts, c in ((ring, outline), (on, colour)):
        for (x, y) in pts:
            if 0 <= x < im.w and 0 <= y < im.h: im.d[(y * im.w + x) * 4:(y * im.w + x) * 4 + 4] = bytes(c)


# ---- palette PNG (the console only takes indexed pictures, without transparency) ------------------------------------------------------

def _median_cut(counts, n):
    boxes = [list(counts.items())]
    while len(boxes) < n:
        boxes.sort(key=lambda b: -len(b))
        big = boxes[0]
        if len(big) < 2: break
        spans = [max(c[0][k] for c in big) - min(c[0][k] for c in big) for k in range(3)]
        k = spans.index(max(spans)); big.sort(key=lambda c: c[0][k]); half = len(big) // 2
        boxes[0:1] = [big[:half], big[half:]]
    pal = []; index = {}
    for i, b in enumerate(boxes):
        tot = sum(c[1] for c in b); pal.append(tuple(sum(c[0][k] * c[1] for c in b) // tot for k in range(3)))
        for c in b: index[c[0]] = i
    return pal, index


def save_png(im, path, colours=256):
    pix = im.rgb(); counts = {}
    for p in pix: counts[p] = counts.get(p, 0) + 1
    if len(counts) <= colours:
        pal = list(counts); index = {c: i for i, c in enumerate(pal)}
    else:
        pal, index = _median_cut(counts, colours)
    raw = bytearray()
    for y in range(im.h):
        raw.append(0); raw += bytes(index[p] for p in pix[y * im.w:(y + 1) * im.w])

    def chunk(kind, data):
        c = kind + data; return struct.pack(">I", len(data)) + c + struct.pack(">I", zlib.crc32(c) & 0xffffffff)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", im.w, im.h, 8, 3, 0, 0, 0)) \
        + chunk(b"PLTE", b"".join(bytes(c) for c in pal)) + chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b"")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f: f.write(png)


# ---- the pictures -------------------------------------------------------------------------------------------------------------------

def _scene(pack, w, h, hill):
    """The title screen's sky and hill, in the game's own pixels: w x h of them, with the top of the grass around line `hill`."""
    t = "titlescreen\\"; im = Image(w, h); sky = pack.picture(t + "sprsky_400x300")
    im.over(sky, (w - sky.w) // 2, min(0, (h - sky.h) // 2))
    grass = pack.picture(t + "sprgrasshillbottom_400x600")
    im.over(grass.crop(((grass.w - w) // 2, 0, (grass.w + w) // 2, h - hill)), 0, hill)
    return im


def draw(textures, out):
    pack = Pack(textures); contents = os.path.join(out, "livearea", "contents")
    logo = pack.picture("imgowlboylogo"); logo = logo.crop(logo.bbox())
    im = _scene(pack, 420, 250, 150).nearest(2); big = logo.nearest(2); im.over(big, (840 - big.w) // 2, 24)
    text(im, 420, 24 + big.h + 24 + 10, "for PlayStation Vita", 4, (255, 214, 102, 255))
    text(im, 828, 488, "Ported by: Ivanderson Bordin", 2, (235, 235, 240, 255), anchor="rs")
    save_png(im, os.path.join(contents, "bg.png"))
    gate = Image(280, 158, fill=(44, 33, 24, 255)); gate.over(logo, (280 - logo.w) // 2, 10)
    text(gate, 140, 130, "PRESS START", 2, (255, 214, 102, 255)); save_png(gate, os.path.join(contents, "startup.png"))
    icon = _scene(pack, 128, 128, 84); small = logo.resize_area(118, round(logo.h * 118 / logo.w)); icon.over(small, 5, 24)
    save_png(icon, os.path.join(out, "icon0.png"))

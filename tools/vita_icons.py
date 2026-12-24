#!/usr/bin/env python3
"""PS Vita button pictures for Owlboy, drawn over the game's own PlayStation set (local use only: the output holds the game's pixels).
The game already has PlayStation buttons; what the Vita lacks is redrawn in the same style, pixel by pixel:
  L2/R2 -> the Vita's L/R shoulder buttons (the wide L1/R1 key, letter only)   L1/R1 -> touching the left/right half of the screen
  Start/Select -> the Vita's small START/SELECT buttons   the options screen's PS4 pad -> a Vita, with its highlights moved.
Usage: vita_icons.py <game Data folder> <output folder> [preview.png]
Writes <out>/Textures/Pack-header.pak and Pack-body.pak (the game's pack with the changed pictures appended, stored without compression,
which the game's LZ4 pickle format allows), <out>/Maps/Menus/optionScreen.ini, and with a third argument a 6x enlarged preview."""
import os, struct, subprocess, sys

def lz4_block(s, n):
    o = bytearray(); i = 0
    while i < len(s):
        t = s[i]; i += 1; l = t >> 4
        if l == 15:
            while True:
                c = s[i]; i += 1; l += c
                if c != 255: break
        o += s[i:i + l]; i += l
        if i >= len(s): break
        d = s[i] | s[i + 1] << 8; i += 2; m = t & 15
        if m == 15:
            while True:
                c = s[i]; i += 1; m += c
                if c != 255: break
        for _ in range(m + 4): o.append(o[-d])
    if len(o) != n: raise ValueError('bad LZ4 block')
    return bytes(o)

class Pack:
    def __init__(self, folder):
        self.h = open(folder + '/Pack-header.pak', 'rb').read(); self.b = open(folder + '/Pack-body.pak', 'rb').read()
        p = 8; self.count = struct.unpack_from('<i', self.h, p)[0]; p += 4; self.items = {}; self.at = {}
        for _ in range(self.count):
            k = struct.unpack_from('<i', self.h, p)[0]; name = self.h[p + 4:p + 4 + k].decode('latin1'); p += 4 + k
            self.at[name] = p; self.items[name] = struct.unpack_from('<4i', self.h, p); p += 16
    def get(self, name):
        ln, w, h, st = self.items[name]; s = self.b[st:st + ln]; dl = [0, 1, 2, 4][s[0] >> 6]
        diff = int.from_bytes(s[1:1 + dl], 'little'); body = s[1 + dl:]
        return Img(w, h, lz4_block(body, len(body) + diff) if diff else body)

class Img:
    def __init__(self, w, h, rgba=None):
        self.w, self.h = w, h; self.p = [tuple(rgba[i:i + 4]) for i in range(0, len(rgba), 4)] if rgba else [(0, 0, 0, 0)] * (w * h)
    def __getitem__(self, xy): x, y = xy; return self.p[y * self.w + x] if 0 <= x < self.w and 0 <= y < self.h else (0, 0, 0, 0)
    def __setitem__(self, xy, c):
        x, y = xy
        if 0 <= x < self.w and 0 <= y < self.h: self.p[y * self.w + x] = c
    def crop(self, x0, y0, w, h):
        o = Img(w, h); o.p = [self[x0 + x, y0 + y] for y in range(h) for x in range(w)]; return o
    def paste(self, o, x0, y0):
        for y in range(o.h):
            for x in range(o.w): self[x0 + x, y0 + y] = o[x, y]
    def bytes(self): return b''.join(bytes(c) for c in self.p)

def hexc(s): return tuple(bytes.fromhex(s)) + ((255,) if len(s) == 6 else ())
# The key caps of the controller sheet
A, B, C, D, E, F, G, H = (hexc(x) for x in ('2e1f1f', '45292b', '4b3e49', '515366', 'b9d1ec', '678c96', '74b9cd', '181614'))
CLEAR = (0, 0, 0, 0)
GLYPH = (E, G)

def glyph_box(f):
    pts = [(x, y) for y in range(4, 20) for x in range(4, 21) if f[x, y] in GLYPH]
    xs = [p[0] for p in pts]; ys = [p[1] for p in pts]
    return min(xs), min(ys), max(xs), max(ys)

def parts(f, box):
    """Column spans of the separate letters inside the glyph box."""
    x0, y0, x1, y1 = box; spans = []; cur = None
    for x in range(x0, x1 + 1):
        on = any(f[x, y] in GLYPH for y in range(y0, y1 + 1))
        if on and cur is None: cur = x
        if not on and cur is not None: spans.append((cur, x - 1)); cur = None
    if cur is not None: spans.append((cur, x1))
    return spans

def strip(f, box):
    """The cap without its letters: each pixel takes the colour its column has just above the letters (the cap's stripes are vertical)."""
    x0, y0, x1, y1 = box; g = Img(f.w, f.h); g.p = list(f.p)
    for x in range(x0 - 1, x1 + 2):
        above, below = f[x, y0 - 1], f[x, y1 + 2]   # a stripe goes on only when it is there on both sides; otherwise plain cap
        for y in range(y0, y1 + 2): g[x, y] = above if above == below else B
    return g

def cap_centre(f, y):
    xs = [x for x in range(f.w) if f[x, y] not in (CLEAR, A, H)]
    return (xs[0] + xs[-1] + 1) / 2

def letter(f, box, span):
    """The pixels of one letter (with the shadow row under it) as an image with transparent holes."""
    x0, y0, x1, y1 = box; sx0, sx1 = span; o = Img(sx1 - sx0 + 1, y1 - y0 + 2)
    for y in range(o.h):
        for x in range(o.w):
            c = f[sx0 + x, y0 + y]; under = f[sx0 + x, y0 - 1]
            if c != under: o[x, y] = c
    return o

def stamp(dst, o, x0, y0):
    for y in range(o.h):
        for x in range(o.w):
            if o[x, y] != CLEAR: dst[x0 + x, y0 + y] = o[x, y]

def shoulder(sheet, row, src_row, which):
    """L/R: the wide key of src_row with only its first letter, centred."""
    for k in range(4):
        f = sheet.crop(k * 25, src_row * 24, 25, 24); box = glyph_box(f); sp = parts(f, box)
        let = letter(f, box, sp[0]); g = strip(f, box)
        cx = cap_centre(g, box[1] - 1); stamp(g, let, round(cx - let.w / 2), box[1])
        sheet.paste(g, k * 25, row * 24)

def touch(sheet, row, src_row, right):
    """Touch: the same key with a small screen whose left or right half is lit."""
    for k in range(4):
        f = sheet.crop(k * 25, src_row * 24, 25, 24); box = glyph_box(f); g = strip(f, box)
        cx = cap_centre(g, box[1] - 1); w, h = 11, 7; x0 = round(cx - w / 2); y0 = box[1]
        for y in range(h):
            for x in range(w):
                edge = x in (0, w - 1) or y in (0, h - 1)
                lit = (x >= w // 2 + 1) if right else (x <= w // 2 - 1)
                g[x0 + x, y0 + y] = E if edge else (G if lit else C)
        for x in range(1, w + 1): g[x0 + x, y0 + h] = A   # the shadow the letters have
        sheet.paste(g, k * 25, row * 24)

FONT = {  # 3x5, the size of the smallest text on the Vita's own buttons
    'S': ['###', '#..', '###', '..#', '###'], 'T': ['###', '.#.', '.#.', '.#.', '.#.'], 'A': ['.#.', '#.#', '###', '#.#', '#.#'],
    'R': ['##.', '#.#', '##.', '#.#', '#.#'], 'E': ['###', '#..', '##.', '#..', '###'], 'L': ['#..', '#..', '#..', '#..', '###'],
    'C': ['###', '#..', '#..', '#..', '###']}

def small_button(sheet, row, word):
    """START/SELECT: the Vita's small oval button with its name under it, in the cap colours; frames 3 and 4 jump like the game's."""
    for k in range(4):
        g = Img(25, 24); up = 0 if k < 2 else 2; cx = 12; bw = 11; x0 = cx - bw // 2; y0 = 5 - up
        for y in range(5):
            for x in range(bw):
                corner = (x in (0, bw - 1)) and y in (0, 4)
                if corner: continue
                edge = x in (0, bw - 1) or y in (0, 4) or (x in (1, bw - 2) and y in (0, 4))
                g[x0 + x, y0 + y] = A if edge else (D if y == 1 else B)
        for x in range(1, bw - 1): g[x0 + x, y0 + 5] = H
        tw = len(word) * 4 - 1; tx = cx - tw // 2; ty = y0 + 8
        for i, ch in enumerate(word):
            for y, line in enumerate(FONT[ch]):
                for x, on in enumerate(line):
                    if on == '#':
                        g[tx + i * 4 + x, ty + y] = E
                        if g[tx + i * 4 + x + 1, ty + y + 1] == CLEAR: g[tx + i * 4 + x + 1, ty + y + 1] = H
        sheet.paste(g, k * 25, row * 24)

# The pause menu's tab hints: white letters with a grey edge and a black shadow
W, P, K = hexc('ffffff'), hexc('6d6a75'), hexc('000000')

def tab_touch(img, right):
    """'< L1' -> '< [screen]': the arrow stays, the letters become the screen with one half lit."""
    o = Img(img.w, img.h); arrow = []
    letters = [x for x in range(img.w) if any(img[x, y] in (W, P, K) for y in range(img.h))]
    # the arrow is the tan-coloured part; keep every pixel that is not white/grey/black letter
    for y in range(img.h):
        for x in range(img.w):
            if img[x, y] not in (W, P, K): o[x, y] = img[x, y]
    xs = letters; x0, x1 = min(xs), max(xs); w, h = 11, 7; sx = (x0 + x1 + 1) // 2 - w // 2; sy = 1
    for y in range(h):
        for x in range(w):
            edge = x in (0, w - 1) or y in (0, h - 1)
            lit = (x >= w // 2 + 1) if right else (x <= w // 2 - 1)
            o[sx + x, sy + y] = W if edge or lit else P
    for x in range(1, w + 1): o[sx + x, sy + h] = K
    for y in range(1, h + 1): o[sx + w, sy + y] = K
    return o

def vita_pad(base):
    """The options screen's picture of the pad: a PS Vita in the same four colours, on the same panel."""
    bg, dark, mid, light = hexc('d1bead'), hexc('b39475'), hexc('c2a991'), hexc('eadcbd')
    o = Img(base.w, base.h)
    for i, c in enumerate(base.p): o.p[i] = bg if c != CLEAR else CLEAR
    def rect(x0, y0, x1, y1, c):
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1): o[x, y] = c
    def disc(cx, cy, r, c, ring=None):
        for y in range(cy - r, cy + r + 1):
            for x in range(cx - r, cx + r + 1):
                d = (x - cx) ** 2 + (y - cy) ** 2
                if d <= r * r + r: o[x, y] = ring if ring and d > (r - 1) * (r - 1) + (r - 1) else c
    # body: a long rounded slab, outline dark, a mid-colour lower edge for depth
    x0, y0, x1, y1, r = 3, 19, 95, 63, 13
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            dx = max(x0 + r - x, 0, x - (x1 - r)); dy = max(y0 + r - y, 0, y - (y1 - r))
            d = dx * dx + dy * dy
            if d <= r * r: o[x, y] = dark if d > (r - 1) * (r - 1) or y in (y0, y1) or x in (x0, x1) else (mid if y >= y1 - 3 else bg)
    rect(10, 15, 24, 18, dark); rect(11, 16, 23, 18, light)              # L
    rect(74, 15, 88, 18, dark); rect(75, 16, 87, 18, light)              # R
    rect(31, 23, 67, 49, dark); rect(32, 24, 66, 48, mid); rect(33, 25, 65, 47, light)   # the screen
    for y in range(26, 47): o[49, y] = mid                                 # its two halves, as the game uses them
    # d-pad, sticks and buttons, drawn light where the game's highlights will sit
    for (x, y) in ((16, 27), (16, 35), (12, 31), (20, 31)): rect(x - 2, y - 2, x + 2, y + 2, light)
    rect(14, 29, 18, 33, light); rect(13, 26, 19, 36, dark); rect(11, 28, 21, 34, dark)
    rect(14, 27, 18, 35, light); rect(12, 29, 20, 33, light)
    disc(20, 51, 5, light, dark); disc(78, 51, 5, light, dark)
    for (x, y) in ((82, 26), (77, 31), (87, 31), (82, 36)): disc(x, y, 3, light, dark)
    disc(8, 54, 3, light, dark)                                            # PS button
    rect(87, 56, 91, 58, dark); rect(88, 57, 90, 57, light)               # START
    rect(87, 51, 91, 53, dark); rect(88, 52, 90, 52, light)               # SELECT
    return o

# Where the options screen's highlights go on the Vita picture (textureId -> texture, x, y; the panel's corner is at 295, 865)
PAD = 295, 865
MOVES = {
    'ps4LT': ('menus\\_controllerinputs\\ps4lb_13x5', 11, 14), 'ps4RT': ('menus\\_controllerinputs\\ps4lb_13x5', 75, 14),
    'ps4LB': ('menus\\_controllerinputs\\button_9x9', 36, 32), 'ps4RB': ('menus\\_controllerinputs\\button_9x9', 54, 32),
    'ps4dpadup': (None, 6, 21), 'ps4dpaddown': (None, 6, 21), 'ps4dpadleft': (None, 6, 21), 'ps4dpadright': (None, 6, 21),
    'ps4square': (None, 73, 27), 'ps4triangle': (None, 78, 22), 'ps4circle': (None, 83, 27), 'ps4x': (None, 78, 32),
    'ps4LS': (None, 14, 45), 'ps4LSup': (None, 14, 42), 'ps4LSdown': (None, 14, 45), 'ps4LSleft': (None, 11, 46), 'ps4LSright': (None, 14, 46),
    'ps4RS': (None, 72, 45), 'ps4RSup': (None, 72, 42), 'ps4RSdown': (None, 72, 45), 'ps4RSleft': (None, 69, 46), 'ps4RSright': (None, 72, 46),
    'ps4home': (None, 4, 50), 'ps4share': (None, 92, 47), 'ps4options': (None, 92, 52),
}

def move_highlights(ini):
    lines = ini.split('\n'); out = []; i = 0; layer = None; touched = set()
    starts = [k for k, l in enumerate(lines) if l.startswith('[')] + [len(lines)]
    for a, b in zip(starts, starts[1:]):
        block = lines[a:b]
        for l in block:
            if l.startswith('name='): layer = l[5:]
        tid = next((l[10:] for l in block if l.startswith('textureId=')), None)
        if layer == 'ps4Layer' and tid in MOVES:
            tex, x, y = MOVES[tid]; touched.add(tid)
            tw, th = (int(v) for v in tex.rsplit('_', 1)[1].split('x')) if tex else (None, None)
            def change(l):
                if tex and l.startswith('texture='): return 'texture=' + tex
                if tex and l.startswith('width='): return 'width=%d' % tw
                if tex and l.startswith('height='): return 'height=%d' % th
                if tex and l.startswith('sourceRect='): return 'sourceRect=0;0;%d;%d' % (tw, th)
                if l.startswith('x='): return 'x=%d' % (PAD[0] + x)
                if l.startswith('y='): return 'y=%d' % (PAD[1] + y)
                if tid == 'ps4RT' and l.startswith('flippedHoriz='): return 'flippedHoriz=0'
                return l
            block = [change(l) for l in block]
        if layer == 'ps4Layer' and 'texture=menus\\_controllerinputs\\touchpad_25x18' in block:   # the Vita has no touch pad on the front
            block = ['x=-1000' if l.startswith('x=') else 'y=-1000' if l.startswith('y=') else l for l in block]
        out += block
    missing = set(MOVES) - touched
    if missing: sys.exit('vita_icons: not found in optionScreen.ini: ' + ' '.join(sorted(missing)))
    return '\n'.join(lines[:starts[0]] + out)

def main():
    data, out = sys.argv[1], sys.argv[2]; pk = Pack(data + '/Textures'); new = {}
    name = 'buttons\\controllersheet_25x24'; sheet = pk.get(name)
    shoulder(sheet, 26, 28, 'R'); shoulder(sheet, 27, 29, 'L')         # psRT, psLT <- the R1/L1 key, letter only
    touch(sheet, 28, 28, True); touch(sheet, 29, 29, False)              # psRB, psLB <- touch right / left
    small_button(sheet, 42, 'START'); small_button(sheet, 43, 'SELECT')
    new[name] = sheet
    p = 'menus\\_pause\\'
    new[p + 'l1_24x11'] = tab_touch(pk.get(p + 'l1_24x11'), False); new[p + 'r1_24x11'] = tab_touch(pk.get(p + 'r1_24x11'), True)
    new[p + 'l2_24x11'] = pk.get(p + 'l_24x11'); new[p + 'r2_24x11'] = pk.get(p + 'r_24x11')
    new['menus\\_options\\ps4_99x79'] = vita_pad(pk.get('menus\\_options\\ps4_99x79'))
    # the pack: the changed pictures appended raw (pickle flag 0: no compression), their header entries pointed at them
    h = bytearray(pk.h); body = bytearray(pk.b)
    for n, img in new.items():
        ln, w, ht, st = pk.items[n]
        if (img.w, img.h) != (w, ht): sys.exit('vita_icons: size changed for ' + n)
        start = len(body); body += b'\x00' + img.bytes()
        struct.pack_into('<4i', h, pk.at[n], 1 + w * ht * 4, w, ht, start)
    os.makedirs(out + '/Textures', exist_ok=True); os.makedirs(out + '/Maps/Menus', exist_ok=True)
    open(out + '/Textures/Pack-header.pak', 'wb').write(h); open(out + '/Textures/Pack-body.pak', 'wb').write(body)
    ini = open(data + '/Maps/Menus/optionScreen.ini', newline='').read()
    open(out + '/Maps/Menus/optionScreen.ini', 'w', newline='').write(move_highlights(ini))
    if len(sys.argv) > 3:   # preview: old and new side by side, 6x
        rows = []
        for n, img in new.items():
            for i, im in enumerate((pk.get(n), img)):
                f = '%s/prev-%d-%s.png' % (out, i, n.replace('\\', '_'))
                subprocess.run(['magick', '-size', '%dx%d' % (im.w, im.h), '-depth', '8', 'rgba:-', f], input=im.bytes(), check=True); rows.append(f)
        subprocess.run(['magick', 'montage'] + rows + ['-tile', '2x', '-geometry', '+6+6', '-background', '#304060', '-filter', 'point', sys.argv[3]], check=True)
    print('vita_icons: %d pictures changed' % len(new))

if __name__ == '__main__':
    main()

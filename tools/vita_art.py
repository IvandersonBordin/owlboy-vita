#!/usr/bin/env python3
"""Draw the LiveArea pictures of the Vita package (icon, background, start gate) from the game copy in build/game.
Usage: tools/vita_art.py <sce_sys folder>      tools/vita_art.py --list <word>   (names of the game's pictures)
The result is made of the game's art: it stays in build/ and is never committed or published."""
import os, struct, sys
from PIL import Image, ImageDraw, ImageFont
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); T = os.environ.get('OWL_TEXTURES', R + '/build/game/Data/Textures').rstrip('/') + '/'

def unpickle(b):
    """K4os LZ4 pickle: a flag byte, the size difference (0, 1, 2 or 4 bytes), one LZ4 block."""
    n = (b[0] >> 6) & 3; n = 4 if n == 3 else n; extra = int.from_bytes(b[1:1 + n], 'little')
    if not n: return bytes(b[1:])
    s = b[1 + n:]; size = len(s) + extra; out = bytearray(); i = 0
    while i < len(s):
        token = s[i]; i += 1; k = token >> 4
        if k == 15:
            while True:
                c = s[i]; i += 1; k += c
                if c != 255: break
        out += s[i:i + k]; i += k
        if i >= len(s): break
        back = s[i] | s[i + 1] << 8; i += 2; k = token & 15
        if k == 15:
            while True:
                c = s[i]; i += 1; k += c
                if c != 255: break
        k += 4; at = len(out) - back
        while k:
            part = out[at:at + k]; out += part; at += len(part); k -= len(part)
    assert len(out) == size, (len(out), size)
    return bytes(out)

def index():
    d = open(T + 'Pack-header.pak', 'rb').read(); n, = struct.unpack_from('<i', d, 8); i = 12; found = {}
    for _ in range(n):
        k, = struct.unpack_from('<i', d, i); name = d[i + 4:i + 4 + k].decode(); i += 4 + k
        found[name] = struct.unpack_from('<iiii', d, i); i += 16
    return found
def picture(found, name):
    length, w, h, start = found[name]
    with open(T + 'Pack-body.pak', 'rb') as f: f.seek(start); raw = unpickle(f.read(length))
    return Image.frombytes('RGBA', (w, h), raw[:w * h * 4])

def text(im, xy, s, size, bold, colour, anchor):
    font = ImageFont.truetype('/usr/share/fonts/liberation/LiberationSans-%s.ttf' % ('Bold' if bold else 'Regular'), size)
    ImageDraw.Draw(im).text(xy, s, colour, font, anchor, stroke_width=2 if bold else 1, stroke_fill=(30, 22, 14, 255))
def scene(found, w, h, hill):
    """The title screen's sky and hill, in the game's own pixels: w x h of them, with the top of the grass around line `hill`."""
    t = 'titlescreen\\'; im = Image.new('RGBA', (w, h)); sky = picture(found, t + 'sprsky_400x300')
    im.paste(sky, ((w - sky.width) // 2, min(0, (h - sky.height) // 2)))
    grass = picture(found, t + 'sprgrasshillbottom_400x600'); im.alpha_composite(grass.crop(((grass.width - w) // 2, 0, (grass.width + w) // 2, h - hill)), (0, hill))
    return im
def save(im, path, colours=256):  # the console only accepts pictures with a palette, without transparency
    os.makedirs(os.path.dirname(path), exist_ok=True); im.convert('RGB').quantize(colours, dither=Image.Dither.NONE).save(path, optimize=True)
def twice(im, n=2): return im.resize((im.width * n, im.height * n), Image.Resampling.NEAREST)

def draw(found, out):
    contents = out + '/livearea/contents/'; logo = picture(found, 'imgowlboylogo'); logo = logo.crop(logo.getbbox())
    im = twice(scene(found, 420, 250, 150))
    big = twice(logo); im.alpha_composite(big, ((840 - big.width) // 2, 24))
    text(im, (420, 24 + big.height + 24), 'for PlayStation Vita', 30, True, (255, 214, 102, 255), 'mm')
    text(im, (828, 488), 'Ported by: Ivanderson Bordin', 16, False, (235, 235, 240, 255), 'rs'); save(im, contents + 'bg.png')
    gate = Image.new('RGBA', (280, 158), (44, 33, 24, 255)); gate.alpha_composite(logo, ((280 - logo.width) // 2, 10))
    text(gate, (140, 130), 'PRESS START', 18, True, (255, 214, 102, 255), 'mm'); save(gate, contents + 'startup.png')
    icon = scene(found, 128, 128, 84); small = logo.resize((118, round(logo.height * 118 / logo.width)), Image.Resampling.LANCZOS)
    icon.alpha_composite(small, (5, 24)); save(icon, out + '/icon0.png')

if __name__ == '__main__':
    found = index()
    if sys.argv[1] == '--list': print('\n'.join(f'{n} {v}' for n, v in sorted(found.items()) if sys.argv[2] in n)); sys.exit()
    if sys.argv[1] == '--save': picture(found, sys.argv[2]).save(sys.argv[3]); sys.exit()
    draw(found, sys.argv[1])

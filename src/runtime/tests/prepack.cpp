// Checks Pack-vita.pak against the game's own pack: every texture must give back exactly the original pixels (a palette image is
// expanded again), the palette bytes must be what PaletteEncode makes of them, and damaged files must be refused.
// Usage: prepack <folder with Pack-header.pak and Pack-body.pak> <Pack-vita.pak>. Build with -fsanitize=address,undefined.
#include "../../vita/palette.h"
#include "../../vita/prepack.h"
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
using Bytes = std::vector<uint8_t>;
static Bytes load(const std::string& f) { std::ifstream i(f, std::ios::binary); return Bytes(std::istreambuf_iterator<char>(i), {}); }
int main(int, char** v) {
    Bytes h = load(std::string(v[1]) + "/Pack-header.pak"), b = load(std::string(v[1]) + "/Pack-body.pak"), f = load(v[2]);
    int64_t n = prepack::CheckHeader(f.data(), f.size());
    if (n < 0) { puts("header refused"); return 1; }
    size_t at = 8; auto num = [&] { int32_t x; memcpy(&x, &h.at(at), 4); at += 4; return x; };
    int count = num(), bad = 0, seen = 0, kinds[9] = {};
    for (int i = 0; i < count; i++) {
        at += num(); int len = num(), w = num(), ht = num(), start = num();
        if (len < 1) continue;
        const uint8_t* p = &b.at(start); (void)b.at(start + len - 1);
        static const int L[] = {0, 1, 2, 4}; int dl = L[*p >> 6]; uint32_t diff = 0; memcpy(&diff, p + 1, dl);
        size_t blen = len - 1 - dl, raw = blen + diff; Bytes rgba(raw);
        if (!diff) memcpy(rgba.data(), p + 1 + dl, raw); else if (!rt::Lz4Decode(p + 1 + dl, blen, rgba.data(), raw)) { printf("texture %d: original block bad\n", i); bad++; continue; }
        prepack::Entry e;
        if (!prepack::Find(f.data(), (uint32_t)n, start, &e) || !prepack::Valid(e, (uint32_t)n, f.size()) || e.wh != ((uint32_t)w << 16 | (uint32_t)ht)) { printf("texture %d: no valid entry\n", i); bad++; continue; }
        seen++; kinds[e.kind]++;
        Bytes out(e.raw + 8);  // a little room behind, like a real array: Lz4Decode must not use it
        memset(out.data() + e.raw, 0xA5, 8);
        if (!prepack::Decode(f.data(), e, out.data()) || out[e.raw] != 0xA5) { printf("texture %d: decode failed\n", i); bad++; continue; }
        out.resize(e.raw);
        if (e.kind == 0) { if (out != rgba) { printf("texture %d: pixels differ\n", i); bad++; } continue; }
        int bits, size; uint8_t* enc = PaletteEncode(rgba.data(), w, ht, &bits, &size);
        if (!enc || bits != (int)e.kind || (size_t)size != out.size() || memcmp(enc, out.data(), size)) { printf("texture %d: palette bytes differ\n", i); bad++; }
        free(enc);
        // expand like the GPU does and compare every pixel with the original
        const uint32_t* pal = (const uint32_t*)out.data(); const uint8_t* px = out.data() + (bits == 8 ? 1024 : 64); size_t line = bits == 8 ? w : (w + 1) / 2;
        for (int y = 0, wrong = 0; y < ht && !wrong; y++) for (int x = 0; x < w; x++) {
            uint8_t q = bits == 8 ? px[y * line + x] : (x & 1 ? px[y * line + x / 2] & 15 : px[y * line + x / 2] >> 4);
            uint32_t want; memcpy(&want, &rgba[((size_t)y * w + x) * 4], 4);
            if (pal[q] != want) { printf("texture %d: pixel %d,%d differs\n", i, x, y); bad++; wrong = 1; break; }
        }
    }
    // damaged files and entries
    Bytes d = f; d[0] ^= 1; bad += prepack::CheckHeader(d.data(), d.size()) >= 0;
    d = f; d[4] = 2; bad += prepack::CheckHeader(d.data(), d.size()) >= 0;
    bad += prepack::CheckHeader(f.data(), f.size() - 1) >= 0;
    prepack::Entry e = prepack::ReadEntry(f.data(), 0), z = e;
    z.offset = (uint32_t)f.size(); bad += prepack::Valid(z, (uint32_t)n, f.size());
    z = e; z.packed = z.raw + 1; bad += prepack::Valid(z, (uint32_t)n, f.size());
    z = e; z.offset = 4; bad += prepack::Valid(z, (uint32_t)n, f.size());
    for (size_t i = 0; i < (size_t)n && i < 300; i++) {  // a cut or scrambled payload is refused or at least stays inside the buffer
        prepack::Entry t = prepack::ReadEntry(f.data(), (uint32_t)i); if (t.packed == t.raw || t.packed < 4) continue;
        Bytes g = f; for (int k = 0; k < 3; k++) g[t.offset + rand() % t.packed] = (uint8_t)rand();
        Bytes out(t.raw); prepack::Decode(g.data(), t, out.data());
    }
    printf("%d textures checked (%d plain, %d 4 bit, %d 8 bit), %d of %d in the game's pack, %d problems\n", seen, kinds[0], kinds[4], kinds[8], seen, count, bad);
    return bad != 0;
}

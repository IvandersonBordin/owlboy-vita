// PC tool: Pack-header.pak + Pack-body.pak -> Pack-vita.pak (layout in src/vita/prepack.h). Every picture that fits 16 or 256 colours is
// stored as the palette image the console's GPU takes, LZ4 compressed; the others keep the game's own LZ4 block.
// Build: g++ -O2 -std=c++17 -Isrc/vita tools/pack_vita.cpp -llz4 -o build/tools/pack_vita ; run: pack_vita <Data/Textures folder> <output file>
#include "../src/vita/palette.h"
#include "../src/vita/prepack.h"
#include <algorithm>
#include <lz4.h>
#include <lz4hc.h>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
using Bytes = std::vector<uint8_t>;
static Bytes load(const std::string& f) { std::ifstream i(f, std::ios::binary); return Bytes(std::istreambuf_iterator<char>(i), {}); }
static int fail(const char* m, int n = 0) { fprintf(stderr, "pack_vita: %s %d\n", m, n); return 1; }
int main(int, char** v) {
    if (!v[1] || !v[2]) return fail("usage: pack_vita <Data/Textures folder> <output file>");
    Bytes h = load(std::string(v[1]) + "/Pack-header.pak"), b = load(std::string(v[1]) + "/Pack-body.pak");
    if (h.size() < 12 || b.empty()) return fail("cannot read the pack");
    size_t at = 8; auto num = [&](int32_t* n) { if (at + 4 > h.size()) return false; memcpy(n, &h[at], 4); at += 4; return true; };
    int32_t count; if (!num(&count)) return fail("short header");
    struct Item { prepack::Entry e; Bytes payload; };
    std::vector<Item> items; size_t palette = 0, plain = 0, stored = 0;
    for (int i = 0; i < count; i++) {
        int32_t nameLen, len, w, ht, start;
        if (!num(&nameLen) || nameLen < 0 || at + nameLen > h.size()) return fail("bad name in texture", i);
        at += nameLen;
        if (!num(&len) || !num(&w) || !num(&ht) || !num(&start)) return fail("short header at texture", i);
        if (len < 1) continue;
        if (start < 0 || w <= 0 || ht <= 0 || w > 0xffff || ht > 0xffff || (size_t)start + len > b.size()) return fail("bad entry", i);
        const uint8_t* p = &b[start]; uint8_t flag = *p;
        static const int L[] = {0, 1, 2, 4}; int dl = L[flag >> 6]; uint32_t diff = 0;
        if ((flag & 7) != 0 || len < 1 + dl) return fail("bad pickle", i);
        memcpy(&diff, p + 1, dl);
        const uint8_t* body = p + 1 + dl; size_t blen = len - 1 - dl, raw = blen + diff;
        uint32_t wh = (uint32_t)w << 16 | (uint32_t)ht;
        auto same = std::find_if(items.begin(), items.end(), [&](const Item& t) { return t.e.start == (uint32_t)start; });
        if (same != items.end()) { if (same->e.wh != wh) return fail("two sizes for one start", i); continue; }
        Item it; it.e = {(uint32_t)start, 0, 0, 0, 0, wh};
        Bytes rgba(raw);
        if (!diff) memcpy(rgba.data(), body, raw); else if (!rt::Lz4Decode(body, blen, rgba.data(), raw)) return fail("bad LZ4 block in texture", i);
        int bits = 0, size = 0; uint8_t* enc = raw == (size_t)w * ht * 4 ? PaletteEncode(rgba.data(), w, ht, &bits, &size) : nullptr;
        if (enc) {  // the palette image, compressed again
            it.e.kind = bits; it.e.raw = size; it.payload.resize(LZ4_compressBound(size));
            int n = LZ4_compress_HC((const char*)enc, (char*)it.payload.data(), size, (int)it.payload.size(), 12);
            if (n <= 0 || n >= size) { it.payload.assign(enc, enc + size); stored++; } else it.payload.resize(n);
            free(enc); palette++;
        } else {  // keeps the game's block (or the raw bytes when it was stored)
            it.e.kind = 0; it.e.raw = (uint32_t)raw; it.payload.assign(body, body + blen); plain++;
        }
        it.e.packed = (uint32_t)it.payload.size();
        items.push_back(std::move(it));
    }
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& c) { return a.e.start < c.e.start; });
    size_t total = prepack::HeaderSize + items.size() * prepack::EntrySize;
    for (auto& it : items) { it.e.offset = (uint32_t)total; total += it.payload.size(); }
    if (total > 0x7fffffffu) return fail("file too large");
    Bytes out(total);
    prepack::Put(&out[0], prepack::Magic); prepack::Put(&out[4], prepack::Version); prepack::Put(&out[8], (uint32_t)items.size()); prepack::Put(&out[12], (uint32_t)total);
    for (size_t i = 0; i < items.size(); i++) {
        prepack::WriteEntry(out.data(), (uint32_t)i, items[i].e);
        memcpy(&out[items[i].e.offset], items[i].payload.data(), items[i].payload.size());
    }
    std::ofstream o(v[2], std::ios::binary | std::ios::trunc); o.write((const char*)out.data(), out.size());
    if (!o.good()) return fail("cannot write the output");
    o.close();
    printf("%zu textures (%zu palette, %zu as the game had them, %zu palette stored uncompressed), %zu bytes\n", items.size(), palette, plain, stored, total);
    return 0;
}

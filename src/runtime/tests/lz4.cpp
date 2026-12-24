// Compares rt::Lz4Decode with a plain byte-by-byte decoder on every texture of the game's pack, then on damaged copies of some of them.
// Usage: lz4 <folder with Pack-header.pak and Pack-body.pak>. Build with -fsanitize=address,undefined for the check, with -O2 for the times.
#include "../include/rt/lz4.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
using Bytes = std::vector<uint8_t>;
static bool plain(const uint8_t* p, size_t n, uint8_t* out, size_t size) {
    const uint8_t* e = p + n; uint8_t *o = out, *oe = o + size;
    while (p < e) {
        size_t t = *p++, ll = t >> 4, ml = t & 15; uint8_t x;
        if (ll == 15) do { if (p >= e) return false; x = *p++; ll += x; } while (x == 255);
        if (ll > (size_t)(e - p) || ll > (size_t)(oe - o)) return false;
        while (ll--) *o++ = *p++;
        if (p >= e) break;
        if (e - p < 2) return false;
        size_t off = p[0] | p[1] << 8; p += 2;
        if (ml == 15) do { if (p >= e) return false; x = *p++; ml += x; } while (x == 255);
        ml += 4;
        if (!off || off > (size_t)(o - out) || ml > (size_t)(oe - o)) return false;
        for (; ml; ml--, o++) *o = o[-(ptrdiff_t)off];
    }
    return o == oe;
}
static Bytes load(std::string f) { std::ifstream i(f, std::ios::binary); return Bytes(std::istreambuf_iterator<char>(i), {}); }
int main(int, char** v) {
    Bytes h = load(std::string(v[1]) + "/Pack-header.pak"), b = load(std::string(v[1]) + "/Pack-body.pak");
    size_t at = 8; auto num = [&] { int32_t n; memcpy(&n, &h.at(at), 4); at += 4; return n; };
    int count = num(), bad = 0, damaged = 0, refused = 0; double fast = 0, slow = 0; size_t total = 0; srand(1);
    for (int i = 0; i < count; i++) {
        at += num(); int len = num(); num(); num(); int start = num();
        if (len < 1) continue;
        const uint8_t* p = &b.at(start); (void)b.at(start + len - 1);
        static const int L[] = {0, 1, 2, 4}; int dl = L[*p >> 6]; uint32_t diff = 0; memcpy(&diff, p + 1, dl);
        if (!diff) continue;
        Bytes in(p + 1 + dl, p + len); size_t size = in.size() + diff; Bytes x(size), y(size); total += size;
        auto t0 = std::chrono::steady_clock::now(); bool r = rt::Lz4Decode(in.data(), in.size(), x.data(), size);
        auto t1 = std::chrono::steady_clock::now(); bool q = plain(in.data(), in.size(), y.data(), size);
        auto t2 = std::chrono::steady_clock::now(); fast += std::chrono::duration<double>(t1 - t0).count(); slow += std::chrono::duration<double>(t2 - t1).count();
        if (!r || !q || x != y) { bad++; printf("texture %d differs\n", i); }
        if (in.size() < 20000) for (int k = 0; k < 20; k++) {
            Bytes d = in; if (k & 1) d.resize(1 + rand() % d.size()); else for (int m = 0; m < 3; m++) d[rand() % d.size()] = (uint8_t)rand();
            Bytes x2(size), y2(size); bool r2 = rt::Lz4Decode(d.data(), d.size(), x2.data(), size), q2 = plain(d.data(), d.size(), y2.data(), size);
            damaged++; refused += !r2; if (r2 != q2 || (r2 && x2 != y2)) { bad++; printf("damaged texture %d differs\n", i); }
        }
    }
    printf("%d textures, %zu MB, %d damaged (%d refused), %d differences; new %.2f s, byte by byte %.2f s\n", count, total >> 20, damaged, refused, bad, fast, slow);
    return bad != 0;
}

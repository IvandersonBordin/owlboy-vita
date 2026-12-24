// Raw LZ4 block decoder. Loading a level unpacks about 170 MB of textures, so it copies in 8-byte steps or larger, never byte by byte.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace rt {
// True when the block is valid and fills exactly `size` bytes. Never reads or writes outside the two buffers, also for damaged input.
inline bool Lz4Decode(const uint8_t* p, size_t packed, uint8_t* out, size_t size) {
    const uint8_t* e = p + packed; uint8_t *o = out, *oe = out + size;
    while (p < e) {
        uint32_t t = *p++; size_t ll = t >> 4, ml = t & 15; uint8_t x;
        if (ll == 15) do { if (p >= e) return false; x = *p++; ll += x; } while (x == 255);
        if (ll > (size_t)(e - p) || ll > (size_t)(oe - o)) return false;
        if (ll <= 16 && e - p >= 16 && oe - o >= 16) std::memcpy(o, p, 16); else std::memcpy(o, p, ll);
        o += ll; p += ll;
        if (p >= e) break;
        if (e - p < 2) return false;
        size_t off = p[0] | p[1] << 8; p += 2;
        if (ml == 15) do { if (p >= e) return false; x = *p++; ml += x; } while (x == 255);
        ml += 4;
        if (!off || off > (size_t)(o - out) || ml > (size_t)(oe - o)) return false;
        uint8_t* end = o + ml;
        if (ml <= 64 && (size_t)(oe - o) >= ml + 8 && (off >= 8 || off == 4)) {  // may write up to 7 bytes too many, later data covers them
            if (off == 4) {  // one pixel repeated, the most common case
                uint32_t pixel; std::memcpy(&pixel, o - 4, 4); uint64_t two = (uint64_t)pixel << 32 | pixel;
                do { std::memcpy(o, &two, 8); o += 8; } while (o < end);
            } else {
                do { uint64_t v; std::memcpy(&v, o - off, 8); std::memcpy(o, &v, 8); o += 8; } while (o < end);
            }
        } else {  // the part already written repeats, so the piece that can be copied doubles each time
            const uint8_t* from = o - off;
            while (o < end) { size_t n = (size_t)(o - from), left = (size_t)(end - o); if (n > left) n = left; std::memcpy(o, from, n); o += n; }
        }
        o = end;
    }
    return o == oe;
}
}  // namespace rt

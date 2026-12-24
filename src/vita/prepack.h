// Layout of Data/Textures/Pack-vita.pak, made on the PC by tools/pack_vita.cpp from Pack-body.pak: the textures as the console wants
// them, so that loading one is a copy and an LZ4 decode instead of 4 bytes per pixel and a palette search.
//   16 bytes header: magic, version, count, whole file size (all little endian 32 bit)
//   count entries of 24 bytes, sorted by `start` (the offset of the texture in Pack-body.pak), then the payloads
// Payload of kind 4 and 8: exactly what glCompressedTexImage2D takes (PaletteEncode in palette.h). Kind 0: RGBA pixels, for pictures
// that do not fit a palette. Either is an LZ4 block of `raw` bytes, or stored as it is when `packed == raw`.
#pragma once
#include "../runtime/include/rt/lz4.h"
#include <stdint.h>
#include <string.h>

namespace prepack {
enum : uint32_t { Magic = 0x564C574F /* "OWLV" */, Version = 1, HeaderSize = 16, EntrySize = 24 };
struct Entry { uint32_t start, offset, packed, raw, kind, wh; };  // wh = width << 16 | height

inline uint32_t Get(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; }
inline void Put(uint8_t* p, uint32_t v) { memcpy(p, &v, 4); }

// Checks the first bytes of the file against its real size. Returns the count, or -1.
inline int64_t CheckHeader(const uint8_t* h, uint64_t fileSize) {
    if (Get(h) != Magic || Get(h + 4) != Version || Get(h + 12) != fileSize || fileSize > 0x7fffffffu) return -1;
    uint64_t count = Get(h + 8);
    return HeaderSize + count * EntrySize <= fileSize ? (int64_t)count : -1;
}
inline Entry ReadEntry(const uint8_t* file, uint32_t i) {
    const uint8_t* p = file + HeaderSize + (size_t)i * EntrySize;
    return Entry{Get(p), Get(p + 4), Get(p + 8), Get(p + 12), Get(p + 16), Get(p + 20)};
}
inline void WriteEntry(uint8_t* file, uint32_t i, const Entry& e) {
    uint8_t* p = file + HeaderSize + (size_t)i * EntrySize;
    Put(p, e.start); Put(p + 4, e.offset); Put(p + 8, e.packed); Put(p + 12, e.raw); Put(p + 16, e.kind); Put(p + 20, e.wh);
}
// Binary search; the index must be complete. Returns false when there is no texture that starts there.
inline bool Find(const uint8_t* file, uint32_t count, uint32_t start, Entry* out) {
    uint32_t lo = 0, hi = count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2; Entry e = ReadEntry(file, mid);
        if (e.start == start) { *out = e; return true; }
        if (e.start < start) lo = mid + 1; else hi = mid;
    }
    return false;
}
// The payload must lie inside the file and the entry must make sense for its kind.
inline bool Valid(const Entry& e, uint32_t count, uint64_t fileSize) {
    uint32_t w = e.wh >> 16, h = e.wh & 0xffff;
    if (e.offset < HeaderSize + (uint64_t)count * EntrySize || (uint64_t)e.offset + e.packed > fileSize || e.packed > e.raw || !e.raw) return false;
    if (e.kind == 0) return true;
    if (e.kind != 4 && e.kind != 8) return false;
    uint64_t line = e.kind == 8 ? w : (w + 1) / 2, size = (e.kind == 8 ? 1024 : 64) + line * h;
    return w && h && size == e.raw;
}
// `out` has room for e.raw bytes.
inline bool Decode(const uint8_t* file, const Entry& e, uint8_t* out) {
    const uint8_t* p = file + e.offset;
    if (e.packed == e.raw) { memcpy(out, p, e.raw); return true; }
    return rt::Lz4Decode(p, e.packed, out, e.raw);
}
}  // namespace prepack

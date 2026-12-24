// Exercises the loader thread (src/runtime/src/prepack.cpp): textures asked for in reverse order while the file still loads must
// match what the file holds, and a missing, cut or foreign file must leave the reader off.
// Build: g++ -std=c++17 -pthread -fsanitize=address,undefined -I src/runtime/include src/runtime/tests/prepack_reader.cpp src/runtime/src/prepack.cpp
// Usage: prepack_reader <Pack-vita.pak> <scratch folder>
#include "rt/prepack.h"
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
extern "C" void rt_log(const char* m) { puts(m); }
int main(int, char** v) {
    std::ifstream in(v[1], std::ios::binary); std::vector<uint8_t> f((std::istreambuf_iterator<char>(in)), {});
    uint32_t n = (uint32_t)prepack::CheckHeader(f.data(), f.size()); int bad = 0;
    rt::PrepackStart(v[1]);
    for (int i = (int)n - 1; i >= 0; i--) {
        prepack::Entry e = prepack::ReadEntry(f.data(), (uint32_t)i), got; const uint8_t* p = nullptr;
        if (!rt::PrepackGet((int32_t)e.start, e.wh >> 16, e.wh & 0xffff, &got, &p) || memcmp(&got, &e, sizeof e) || memcmp(p, f.data() + e.offset, e.packed)) { bad++; printf("texture %d wrong\n", i); }
    }
    prepack::Entry got; const uint8_t* p;
    bad += rt::PrepackGet(-5, 1, 1, &got, &p) || rt::PrepackGet(0x7ffffff0, 1, 1, &got, &p);  // not in the file: refused, once logged
    bad += rt::PrepackGet((int32_t)prepack::ReadEntry(f.data(), 0).start, 3, 3, &got, &p);       // wrong size
    printf("%u textures read in reverse while loading, %d problems, loading=%d\n", n, bad, rt::PrepackLoading());
    return bad != 0;
}

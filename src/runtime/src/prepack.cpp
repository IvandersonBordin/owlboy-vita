#include "rt/prepack.h"
#include <stdio.h>
#include <stdlib.h>
#ifdef __vita__
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/cpu.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#else
#include <thread>
#include <chrono>
#endif

extern "C" void rt_log(const char* s);

namespace rt {
namespace {
enum { Off = 0, Loading = 1, Done = 2, Failed = 3 };
constexpr size_t Chunk = 1u << 20;                 // one read; the progress is published after each
constexpr uint64_t KeepFree = 30u << 20;           // system memory that must stay free on the console
struct State {
    uint8_t* base = nullptr; uint32_t size = 0, count = 0, indexEnd = 0;
    volatile uint32_t loaded = 0; volatile int state = Off; volatile int warned = 0;
    char path[256]; int32_t block = -1;
} g;

void Log(const char* what, const char* detail = "") { char t[400]; snprintf(t, sizeof t, "prepack: %s%s", what, detail); rt_log(t); }
void WarnOnce(const char* what) { if (!__atomic_exchange_n(&g.warned, 1, __ATOMIC_ACQ_REL)) Log(what, " (the original pack is used)"); }
void Sleep() {
#ifdef __vita__
    sceKernelDelayThread(300);
#else
    std::this_thread::sleep_for(std::chrono::microseconds(300));
#endif
}
uint32_t Loaded() { return __atomic_load_n(&g.loaded, __ATOMIC_ACQUIRE); }

#ifdef __vita__
typedef SceUID File;
File OpenFile(const char* p, uint64_t* size) {
    SceIoStat st; if (sceIoGetstat(p, &st) < 0) return -1;
    *size = (uint64_t)st.st_size; return sceIoOpen(p, SCE_O_RDONLY, 0);
}
int ReadFile(File f, void* to, size_t n) { return sceIoRead(f, to, n); }
void CloseFile(File f) { sceIoClose(f); }
uint8_t* Allocate(uint32_t size) {  // a block of the user memory that is outside every heap of the program
    SceKernelFreeMemorySizeInfo info; info.size = sizeof info;
    if (sceKernelGetFreeMemorySize(&info) < 0) { Log("cannot ask for the free memory"); return nullptr; }
    uint32_t round = (size + 4095u) & ~4095u;
    if ((uint64_t)round + KeepFree > (uint32_t)info.size_user) { char t[80]; snprintf(t, sizeof t, " (%u KB wanted, %d KB free, 30 MB must stay)", round >> 10, info.size_user >> 10); Log("not enough memory", t); return nullptr; }
    g.block = sceKernelAllocMemBlock("owl_prepack", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, round, nullptr);
    if (g.block < 0) { Log("the memory block was refused"); return nullptr; }
    void* base = nullptr;
    if (sceKernelGetMemBlockBase(g.block, &base) < 0 || !base) { sceKernelFreeMemBlock(g.block); g.block = -1; Log("no address for the memory block"); return nullptr; }
    return (uint8_t*)base;
}
#else
typedef FILE* File;
File OpenFile(const char* p, uint64_t* size) {
    FILE* f = fopen(p, "rb"); if (!f) return nullptr;
    fseek(f, 0, SEEK_END); *size = (uint64_t)ftell(f); fseek(f, 0, SEEK_SET); return f;
}
int ReadFile(File f, void* to, size_t n) { return (int)fread(to, 1, n, f); }
void CloseFile(File f) { fclose(f); }
uint8_t* Allocate(uint32_t size) { return (uint8_t*)malloc(size); }
#endif

void Run(File f) {
    uint32_t at = 0; bool ok = true;
    while (at < g.size) {
        uint32_t want = g.size - at < Chunk ? g.size - at : (uint32_t)Chunk;
        int n = ReadFile(f, g.base + at, want);
        if (n <= 0) { ok = false; break; }
        at += (uint32_t)n; __atomic_store_n(&g.loaded, at, __ATOMIC_RELEASE);
    }
    CloseFile(f);
    if (ok && prepack::CheckHeader(g.base, g.size) < 0) ok = false;  // the bytes in memory must still be what the first check saw
    if (!ok) { char t[100]; snprintf(t, sizeof t, "read failed after %u KB", at >> 10); Log(t); }
#ifndef OWL_RELEASE
    else { char t[100]; snprintf(t, sizeof t, "loaded %u KB", at >> 10); Log(t); }
#endif
    __atomic_store_n(&g.state, ok ? Done : Failed, __ATOMIC_RELEASE);
}
#ifdef __vita__
File threadFile;
int Entry(SceSize, void*) { Run(threadFile); return 0; }
#endif
}  // namespace

void PrepackStart(const char* path) {
    if (g.state != Off) return;
    snprintf(g.path, sizeof g.path, "%s", path);
    uint64_t size = 0; File f = OpenFile(path, &size);
#ifdef __vita__
    bool open = f >= 0;
#else
    bool open = f != nullptr;
#endif
    if (!open) { Log("cannot open ", path); return; }
    uint8_t head[prepack::HeaderSize];
    int64_t count = ReadFile(f, head, sizeof head) == (int)sizeof head ? prepack::CheckHeader(head, size) : -1;
    if (count < 0) { CloseFile(f); Log("wrong size or version: ", path); return; }
    g.size = (uint32_t)size; g.count = (uint32_t)count; g.indexEnd = prepack::HeaderSize + g.count * prepack::EntrySize;
    g.base = Allocate(g.size);
    if (!g.base) { CloseFile(f); return; }
    // the thread reads the whole file again from the start: the first 16 bytes were only a check
#ifdef __vita__
    sceIoLseek(f, 0, SCE_SEEK_SET); threadFile = f;
    __atomic_store_n(&g.state, Loading, __ATOMIC_RELEASE);
    SceUID th = sceKernelCreateThread("owl_prepack", Entry, 0x10000100 + 30, 16 * 1024, 0, SCE_KERNEL_CPU_MASK_USER_2, nullptr);
    if (th < 0 || sceKernelStartThread(th, 0, nullptr) < 0) { __atomic_store_n(&g.state, Failed, __ATOMIC_RELEASE); CloseFile(f); Log("cannot start the loader thread"); return; }
#else
    fseek(f, 0, SEEK_SET);
    __atomic_store_n(&g.state, Loading, __ATOMIC_RELEASE);
    std::thread([f] { Run(f); }).detach();
#endif
#ifndef OWL_RELEASE
    char t[100]; snprintf(t, sizeof t, "loading %u KB, %u textures", g.size >> 10, g.count); Log(t);
#endif
}

bool PrepackGet(int32_t start, int32_t width, int32_t height, prepack::Entry* entry, const uint8_t** payload) {
    int s = __atomic_load_n(&g.state, __ATOMIC_ACQUIRE);
    if (s == Off) return false;
    auto wait = [&](uint32_t upTo) {  // true when the first `upTo` bytes are in memory
        while (Loaded() < upTo) { if (__atomic_load_n(&g.state, __ATOMIC_ACQUIRE) == Failed) return false; Sleep(); }
        return true;
    };
    if (!wait(g.indexEnd)) { WarnOnce("the load failed"); return false; }
    prepack::Entry e;
    if (start < 0 || !prepack::Find(g.base, g.count, (uint32_t)start, &e) || e.wh != ((uint32_t)width << 16 | (uint32_t)height) || !prepack::Valid(e, g.count, g.size)) {
        WarnOnce("a texture is not in the file or does not match"); return false;
    }
    if (!wait(e.offset + e.packed)) { WarnOnce("the load failed"); return false; }
    *entry = e; *payload = g.base + e.offset; return true;
}
bool PrepackLoading() { return __atomic_load_n(&g.state, __ATOMIC_ACQUIRE) == Loading; }
}  // namespace rt

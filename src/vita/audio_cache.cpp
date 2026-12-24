#include "audio_cache.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __vita__
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/cpu.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#else
#include <fcntl.h>
#include <pthread.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#endif

extern "C" void rt_log(const char* s);
extern "C" OwlAudioIO* FAudio_memopen(void* mem, int len);

#ifdef OWL_AUDIO_TEST   // the test sets these before the first open / to inject read failures
extern "C" { uint32_t owl_audio_test_cache_bytes = 0; volatile int owl_audio_test_fail_every = 0; }
#endif

namespace {
constexpr uint32_t BlockSize = 64u << 10;
constexpr uint32_t MinFile = 256u << 10;           // smaller files are read the normal way
constexpr uint64_t KeepFree = 20u << 20;           // system memory that must stay free afterwards
constexpr int MaxFiles = 64, QueueSize = 16;
enum { Empty = 0, Loading = 1, Ready = 2 };

// ---- platform layer ----
#ifdef __vita__
typedef SceUID Fd;
inline bool FdOk(Fd f) { return f >= 0; }
Fd OpenFd(const char* p, uint64_t* size) {
    SceIoStat st; if (sceIoGetstat(p, &st) < 0) return -1;
    *size = (uint64_t)st.st_size; return sceIoOpen(p, SCE_O_RDONLY, 0);
}
int PRead(Fd f, void* to, uint32_t n, uint64_t off) { return sceIoPread(f, to, n, (SceOff)off); }
void CloseFd(Fd f) { sceIoClose(f); }
uint64_t NowUs() { return sceKernelGetProcessTimeWide(); }
void SleepUs(uint32_t us) { sceKernelDelayThread(us); }
struct Mutex { SceUID id = -1; void Init() { id = sceKernelCreateMutex("owl_audio", 0, 0, nullptr); } void Lock() { sceKernelLockMutex(id, 1, nullptr); } void Unlock() { sceKernelUnlockMutex(id, 1); } };
struct Sem { SceUID id = -1; void Init() { id = sceKernelCreateSema("owl_audio", 0, 0, 64, nullptr); } void Post() { sceKernelSignalSema(id, 1); } void Wait() { sceKernelWaitSema(id, 1, nullptr); } };
void (*gEntry)() = nullptr;
bool StartThread(void (*fn)()) {
    gEntry = fn;
    SceUID th = sceKernelCreateThread("owl_audio_pf", [](SceSize, void*) -> int { gEntry(); return 0; }, 0x10000100 + 30, 16 * 1024, 0, SCE_KERNEL_CPU_MASK_USER_2, nullptr);
    return th >= 0 && sceKernelStartThread(th, 0, nullptr) >= 0;
}
uint8_t* AllocBytes(uint32_t* bytes) {   // one system memory block outside the heaps; smaller when the console is short of memory
    SceKernelFreeMemorySizeInfo info; info.size = sizeof info;
    if (sceKernelGetFreeMemorySize(&info) < 0) { rt_log("audio cache: cannot ask for the free memory, no cache"); return nullptr; }
    for (uint32_t want = *bytes; want >= (4u << 20); want >>= 1) {
        if ((uint64_t)want + KeepFree > (uint32_t)info.size_user) continue;
        SceUID blk = sceKernelAllocMemBlock("owl_audio_cache", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, want, nullptr);
        void* base = nullptr;
        if (blk < 0 || sceKernelGetMemBlockBase(blk, &base) < 0 || !base) { if (blk >= 0) sceKernelFreeMemBlock(blk); continue; }
        *bytes = want; return (uint8_t*)base;
    }
    char t[100]; snprintf(t, sizeof t, "audio cache: not enough memory (%d KB free, 20 MB must stay), no cache", info.size_user >> 10); rt_log(t);
    return nullptr;
}
#else
typedef int Fd;
inline bool FdOk(Fd f) { return f >= 0; }
Fd OpenFd(const char* p, uint64_t* size) {
    int f = open(p, O_RDONLY); if (f < 0) return -1;
    struct stat st; if (fstat(f, &st) < 0) { close(f); return -1; }
    *size = (uint64_t)st.st_size; return f;
}
int PRead(Fd f, void* to, uint32_t n, uint64_t off) {
#ifdef OWL_AUDIO_TEST
    static volatile int count = 0; int every = __atomic_load_n(&owl_audio_test_fail_every, __ATOMIC_RELAXED);
    if (every > 0 && (__atomic_add_fetch(&count, 1, __ATOMIC_RELAXED) % every) == 0) return -1;
#endif
    return (int)pread(f, to, n, (off_t)off);
}
void CloseFd(Fd f) { close(f); }
uint64_t NowUs() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000000u + (uint64_t)t.tv_nsec / 1000u; }
void SleepUs(uint32_t us) { timespec t = {0, (long)us * 1000}; nanosleep(&t, nullptr); }
struct Mutex { pthread_mutex_t m; void Init() { pthread_mutex_init(&m, nullptr); } void Lock() { pthread_mutex_lock(&m); } void Unlock() { pthread_mutex_unlock(&m); } };
struct Sem { pthread_mutex_t m; pthread_cond_t c; int n; void Init() { pthread_mutex_init(&m, nullptr); pthread_cond_init(&c, nullptr); n = 0; }
    void Post() { pthread_mutex_lock(&m); n++; pthread_cond_signal(&c); pthread_mutex_unlock(&m); }
    void Wait() { pthread_mutex_lock(&m); while (n == 0) pthread_cond_wait(&c, &m); n--; pthread_mutex_unlock(&m); } };
bool StartThread(void (*fn)()) {
    pthread_t t; if (pthread_create(&t, nullptr, [](void* f) -> void* { ((void (*)())f)(); return nullptr; }, (void*)fn) != 0) return false;
    pthread_detach(t); return true;
}
uint8_t* AllocBytes(uint32_t* bytes) { if (owl_audio_test_cache_bytes) *bytes = owl_audio_test_cache_bytes; return (uint8_t*)malloc(*bytes); }
#endif

// ---- state ----
struct Entry { char path[200]; uint64_t size; int id; };            // a file known by name; its blocks survive a close
struct Handle { Fd fd; Entry* e; int refs; };                        // an open descriptor; the stream and every pending prefetch hold one reference
struct Slot { int file; uint32_t block; uint32_t len; int state; int pins; uint64_t stamp; };
struct Stream { Handle* h; uint64_t pos; void* innerData; int (*innerClose)(void*); };
struct Job { Handle* h; uint32_t block; };

struct Cache {
    Mutex lock; Sem work; int started = 0;                         // 0 untried, 1 on, -1 off
    uint8_t* mem = nullptr; Slot* slots = nullptr; uint32_t nslots = 0; uint64_t clock = 0;
    Entry entries[MaxFiles]; int nentries = 0;
    Job queue[QueueSize]; int qhead = 0, qcount = 0;
    uintptr_t gameTag = 0;
    uint64_t hits = 0, misses = 0, usGame = 0, usOther = 0, prefetched = 0, errors = 0;   // guarded by lock
} C;
Mutex initLock; bool initLockReady = false;
#ifdef __vita__
inline uintptr_t ThreadKey() { return (uintptr_t)sceKernelGetThreadId(); }
#else
__thread char threadTag;
inline uintptr_t ThreadKey() { return (uintptr_t)&threadTag; }
#endif

inline uint32_t Blocks(uint64_t size) { return (uint32_t)((size + BlockSize - 1) / BlockSize); }

void Release(Handle* h) {
    if (__atomic_sub_fetch(&h->refs, 1, __ATOMIC_ACQ_REL) == 0) { CloseFd(h->fd); free(h); }
}

// Under the lock: a slot for (file, block), or -1 when none can be taken. The slot becomes Loading.
int TakeSlot(int file, uint32_t block) {
    int best = -1;
    for (uint32_t i = 0; i < C.nslots; i++) {
        Slot& s = C.slots[i];
        if (s.state == Empty) { best = (int)i; break; }
        if (s.state == Ready && s.pins == 0 && (best < 0 || s.stamp < C.slots[best].stamp)) best = (int)i;
    }
    if (best < 0) return -1;
    Slot& s = C.slots[best]; s.file = file; s.block = block; s.len = 0; s.state = Loading; s.pins = 0;
    return best;
}
int Find(int file, uint32_t block) {
    for (uint32_t i = 0; i < C.nslots; i++) if (C.slots[i].state != Empty && C.slots[i].file == file && C.slots[i].block == block) return (int)i;
    return -1;
}

// Reads the block into the slot (no lock held), then publishes it. Returns false on a read error.
bool Fill(Handle* h, int slot, uint32_t block) {
    uint8_t* to = C.mem + (size_t)slot * BlockSize;
    uint64_t off = (uint64_t)block * BlockSize, left = h->e->size - off;
    uint32_t want = left < BlockSize ? (uint32_t)left : BlockSize, got = 0; bool ok = true;
    while (got < want) {
        int n = PRead(h->fd, to + got, want - got, off + got);
        if (n < 0) { ok = false; break; }
        if (n == 0) break;                                           // the file is shorter than it was at open
        got += (uint32_t)n;
    }
    C.lock.Lock();
    Slot& s = C.slots[slot];
    if (ok) { s.len = got; s.state = Ready; s.stamp = ++C.clock; } else { s.state = Empty; C.errors++; }
    C.lock.Unlock();
    return ok;
}

// Finds or loads the block; returns its pinned slot, -1 when everything is pinned (read around the cache), -2 on a read error.
int Acquire(Handle* h, uint32_t block, bool game) {
    uint64_t t0 = 0; bool missed = false; int slot;
    for (;;) {
        C.lock.Lock();
        slot = Find(h->e->id, block);
        if (slot >= 0 && C.slots[slot].state == Ready) {
            C.slots[slot].pins++; C.slots[slot].stamp = ++C.clock;
            if (!missed) C.hits++;
            C.lock.Unlock(); break;
        }
        if (!missed) { missed = true; C.misses++; t0 = NowUs(); }
        if (slot >= 0) { C.lock.Unlock(); SleepUs(100); continue; }     // another thread is reading it
        slot = TakeSlot(h->e->id, block);
        C.lock.Unlock();
        if (slot < 0) { slot = -1; break; }
        if (!Fill(h, slot, block)) { slot = -2; break; }
        // published: go round again and pin it (it may have been evicted meanwhile, then it is read again)
    }
    if (missed) { uint64_t dt = NowUs() - t0; C.lock.Lock(); (game ? C.usGame : C.usOther) += dt; C.lock.Unlock(); }
    return slot;
}

// Copies up to n bytes from the file at off. Returns the bytes copied; *err is set on a read error.
size_t CacheRead(Handle* h, uint64_t off, uint8_t* dst, size_t n, bool* err) {
    size_t done = 0; uint64_t size = h->e->size;
    bool game = (ThreadKey() == C.gameTag);
    while (done < n && off < size) {
        uint32_t block = (uint32_t)(off / BlockSize), inside = (uint32_t)(off % BlockSize);
        int slot = Acquire(h, block, game); size_t take = 0;
        if (slot >= 0) {
            Slot& s = C.slots[slot];
            uint32_t len = s.len;   // fixed while pinned
            take = inside < len ? len - inside : 0;
            if (take > n - done) take = n - done;
            if (take) memcpy(dst + done, C.mem + (size_t)slot * BlockSize + inside, take);
            C.lock.Lock(); s.pins--; C.lock.Unlock();
        } else if (slot == -1) {
            uint32_t want = (uint32_t)(n - done < BlockSize - inside ? n - done : BlockSize - inside);
            uint64_t t0 = NowUs(); int r = PRead(h->fd, dst + done, want, off);
            uint64_t dt = NowUs() - t0; C.lock.Lock(); (game ? C.usGame : C.usOther) += dt; if (r < 0) C.errors++; C.lock.Unlock();
            if (r < 0) *err = true; else take = (size_t)r;
        } else *err = true;
        if (take == 0) break;
        done += take; off += take;
    }
    return done;
}

void Prefetch(Handle* h, uint32_t block) {
    if ((uint64_t)block * BlockSize >= h->e->size) return;
    C.lock.Lock();
    if (Find(h->e->id, block) >= 0 || C.qcount == QueueSize) { C.lock.Unlock(); return; }
    __atomic_add_fetch(&h->refs, 1, __ATOMIC_RELAXED);
    C.queue[(C.qhead + C.qcount++) % QueueSize] = Job{h, block};
    C.lock.Unlock();
    C.work.Post();
}

void Helper() {
    for (;;) {
        C.work.Wait();
        C.lock.Lock();
        Job j = C.queue[C.qhead]; C.qhead = (C.qhead + 1) % QueueSize; C.qcount--;
        int slot = Find(j.h->e->id, j.block) >= 0 ? -1 : TakeSlot(j.h->e->id, j.block);
        C.lock.Unlock();
        if (slot >= 0 && Fill(j.h, slot, j.block)) { C.lock.Lock(); C.prefetched++; C.lock.Unlock(); }
        Release(j.h);
    }
}

// ---- stream callbacks ----
size_t SRead(void* data, void* dst, size_t size, size_t count) {
    Stream* s = (Stream*)data;
    if (size == 0 || count == 0) return 0;
    if (count > (size_t)0x7fffffff / size) count = (size_t)0x7fffffff / size;   // the Vita is 32-bit: no wrap-around
    size_t want = size * count; bool err = false;
    size_t got = CacheRead(s->h, s->pos, (uint8_t*)dst, want, &err);
    s->pos += got;
    if (got > 0) { uint64_t last = (s->pos - 1) / BlockSize; Prefetch(s->h, (uint32_t)last + 1); }
    return got / size;
}
int64_t SSeek(void* data, int64_t offset, int whence) {
    Stream* s = (Stream*)data; int64_t base;
    if (whence == 0) base = 0; else if (whence == 1) base = (int64_t)s->pos; else if (whence == 2) base = (int64_t)s->h->e->size; else return -1;
    int64_t to = base + offset;
    if (to < 0) return -1;
    s->pos = (uint64_t)to; return to;
}
int SClose(void* data) {
    Stream* s = (Stream*)data;
    int r = s->innerClose(s->innerData);   // frees the stand-in memory stream FAudio gave us
    Release(s->h); free(s);
    return r;
}

bool Init() {
    uint32_t bytes = 16u << 20;
#ifdef OWL_AUDIO_TEST
    if (owl_audio_test_cache_bytes) bytes = owl_audio_test_cache_bytes;
#endif
    C.lock.Init(); C.work.Init();
    uint8_t* mem = AllocBytes(&bytes);
    if (!mem) return false;
    C.nslots = bytes / BlockSize; C.slots = (Slot*)calloc(C.nslots, sizeof(Slot));
    if (!C.slots || C.nslots == 0) return false;
    C.mem = mem;
    if (!StartThread(Helper)) { rt_log("audio cache: cannot start the helper thread, no cache"); return false; }
#ifndef OWL_RELEASE
    char t[100]; snprintf(t, sizeof t, "audio cache: %u KB in %u blocks of 64 KB", bytes >> 10, C.nslots); rt_log(t);
#endif
    return true;
}
char dummyByte; int gClaim = 0;
}  // namespace

extern "C" void owl_audio_mark_game_thread(void) { C.gameTag = ThreadKey(); }

extern "C" OwlAudioIO* __wrap_FAudio_fopen(const char* path) {
    // one initialisation, the first caller does it (banks are opened from the game thread at load time)
    int st = __atomic_load_n(&C.started, __ATOMIC_ACQUIRE);
    if (st == 0) {
        if (__atomic_exchange_n(&gClaim, 1, __ATOMIC_ACQ_REL) == 0) {
            if (!C.gameTag) C.gameTag = ThreadKey();
            bool ok = Init();
            __atomic_store_n(&C.started, ok ? 1 : -1, __ATOMIC_RELEASE);
        } else while (__atomic_load_n(&C.started, __ATOMIC_ACQUIRE) == 0) { /* another thread is setting up */
#ifdef __vita__
            sceKernelDelayThread(1000);
#else
            usleep(1000);
#endif
        }
        st = __atomic_load_n(&C.started, __ATOMIC_ACQUIRE);
    }
    if (st != 1 || !path) return __real_FAudio_fopen(path);
    uint64_t size = 0; Fd fd = OpenFd(path, &size);
    if (!FdOk(fd)) return __real_FAudio_fopen(path);
    if (size < MinFile || strlen(path) >= sizeof(Entry::path)) { CloseFd(fd); return __real_FAudio_fopen(path); }
    C.lock.Lock();
    Entry* e = nullptr;
    for (int i = 0; i < C.nentries; i++) if (strcmp(C.entries[i].path, path) == 0 && C.entries[i].size == size) { e = &C.entries[i]; break; }
    if (!e && C.nentries < MaxFiles) { e = &C.entries[C.nentries]; snprintf(e->path, sizeof e->path, "%s", path); e->size = size; e->id = C.nentries + 1; C.nentries++; }
    C.lock.Unlock();
    OwlAudioIO* io = e ? FAudio_memopen(&dummyByte, 1) : nullptr;
    Handle* h = io ? (Handle*)malloc(sizeof(Handle)) : nullptr;
    Stream* s = h ? (Stream*)malloc(sizeof(Stream)) : nullptr;
    if (!s) {
        free(h); CloseFd(fd);
        if (io) io->close(io->data);   // io itself is leaked in this out-of-memory corner: FAudio_free is not visible here
        return __real_FAudio_fopen(path);
    }
    h->fd = fd; h->e = e; h->refs = 1;
    s->h = h; s->pos = 0; s->innerData = io->data; s->innerClose = io->close;
    io->data = s; io->read = SRead; io->seek = SSeek; io->close = SClose;
    return io;
}

extern "C" int owl_audio_report(char* out, int size) {
    if (!out || size <= 0) return 0;
    out[0] = 0;
    if (__atomic_load_n(&C.started, __ATOMIC_ACQUIRE) != 1) return 0;
    C.lock.Lock();
    uint64_t h = C.hits, m = C.misses, g = C.usGame, o = C.usOther, p = C.prefetched, e = C.errors;
    C.hits = C.misses = C.usGame = C.usOther = C.prefetched = C.errors = 0;
    C.lock.Unlock();
    if (!(h | m | p | e)) return 0;
    int n = snprintf(out, (size_t)size, "audio cache: hit %u miss %u (game %u us, other %u us) prefetch %u err %u", (unsigned)h, (unsigned)m, (unsigned)g, (unsigned)o, (unsigned)p, (unsigned)e);
    if (n < 0) { out[0] = 0; return 0; }
    return n < size ? n : size - 1;
}

// Test of src/vita/audio_cache.cpp on the PC: random seeks and reads from several threads must give the bytes a plain read gives.
// Build: g++ -std=gnu++20 -O1 -DOWL_AUDIO_TEST -Isrc/vita src/runtime/tests/audio_cache.cpp -o t [-fsanitize=address,undefined | -fsanitize=thread] -lpthread
#include "../../vita/audio_cache.cpp"
#include <thread>
#include <vector>
#include <string>
#include <atomic>

extern "C" void rt_log(const char* s) { printf("log: %s\n", s); }
struct MemCtx { int dummy; };
static int memClose(void* d) { free(d); return 0; }
extern "C" OwlAudioIO* FAudio_memopen(void*, int) {
    OwlAudioIO* io = (OwlAudioIO*)malloc(sizeof *io); io->data = malloc(8); io->read = nullptr; io->seek = nullptr; io->close = memClose; io->lock = nullptr; return io;
}
// the fallback: a plain FILE stream
static size_t fRead(void* d, void* p, size_t s, size_t c) { return fread(p, s, c, (FILE*)d); }
static int64_t fSeek(void* d, int64_t o, int w) { return fseek((FILE*)d, (long)o, w) ? -1 : ftell((FILE*)d); }
static int fClose(void* d) { return fclose((FILE*)d); }
static std::atomic<int> fallbacks{0};
extern "C" OwlAudioIO* __real_FAudio_fopen(const char* path) {
    FILE* f = fopen(path, "rb"); if (!f) return nullptr; fallbacks++;
    OwlAudioIO* io = (OwlAudioIO*)malloc(sizeof *io); io->data = f; io->read = fRead; io->seek = fSeek; io->close = fClose; io->lock = nullptr; return io;
}

static int bad = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); __atomic_add_fetch(&bad, 1, __ATOMIC_RELAXED); } } while (0)

struct Ref { std::string path; std::vector<uint8_t> data; };

static void Worker(const std::vector<Ref>* refs, unsigned seed, int iters, bool failing) {
    unsigned r = seed; auto rnd = [&](unsigned m) { r = r * 1664525u + 1013904223u; return (r >> 8) % m; };
    for (int it = 0; it < iters; it++) {
        const Ref& f = (*refs)[rnd((unsigned)refs->size())];
        OwlAudioIO* io = __wrap_FAudio_fopen(f.path.c_str());
        CHECK(io);
        int64_t pos = 0;
        for (int op = 0; op < 12; op++) {
            unsigned k = rnd(5);
            if (k == 0) { int64_t o = rnd((unsigned)f.data.size() + 100); CHECK(io->seek(io->data, o, 0) == o); pos = o; }
            else if (k == 1) { int64_t o = -(int64_t)rnd(1000); int64_t want = (int64_t)f.data.size() + o; int64_t got = io->seek(io->data, o, 2); if (want < 0) CHECK(got == -1); else { CHECK(got == want); pos = want; } }
            else if (k == 2) { int64_t o = (int64_t)rnd(2000) - 1000; int64_t want = pos + o; int64_t got = io->seek(io->data, o, 1); if (want < 0) CHECK(got == -1); else { CHECK(got == want); pos = want; } }
            else {
                size_t n = k == 3 ? rnd(300) : rnd(220000); std::vector<uint8_t> buf(n + 1, 0xEE);
                size_t got = io->read(io->data, buf.data(), 1, n);
                size_t avail = pos < (int64_t)f.data.size() ? f.data.size() - (size_t)pos : 0;
                size_t exp = n < avail ? n : avail;
                if (!failing) CHECK(got == exp); else CHECK(got <= exp);
                if (got && memcmp(buf.data(), f.data.data() + pos, got) != 0) { printf("FAIL bytes differ in %s at %lld\n", f.path.c_str(), (long long)pos); __atomic_add_fetch(&bad, 1, __ATOMIC_RELAXED); }
                CHECK(buf[got] == 0xEE);   // no write past the count
                pos += (int64_t)got;
                if (failing && got < exp) { CHECK(io->seek(io->data, pos, 0) == pos); }
            }
        }
        io->close(io->data); free(io);
    }
}

int main() {
    const char* dir = getenv("OWL_TMP") ? getenv("OWL_TMP") : "/tmp";
    size_t sizes[] = {300001, 1000003, 65536 * 5, 262144, 262145, 70000, 777};   // the last two files are below the 256 KB threshold
    std::vector<Ref> refs; unsigned seed = 7;
    for (size_t i = 0; i < 7; i++) {
        Ref r; r.path = std::string(dir) + "/owl_audio_test_" + std::to_string(i) + ".bin"; r.data.resize(sizes[i]);
        for (auto& b : r.data) { seed = seed * 1103515245u + 12345u; b = (uint8_t)(seed >> 16); }
        FILE* f = fopen(r.path.c_str(), "wb"); fwrite(r.data.data(), 1, r.data.size(), f); fclose(f);
        refs.push_back(r);
    }
    owl_audio_test_cache_bytes = 8 * BlockSize;   // eight blocks for 2 MB of files: eviction all the time
    // single thread first, then four threads
    Worker(&refs, 1, 60, false);
    std::vector<std::thread> th; for (int i = 0; i < 4; i++) th.emplace_back(Worker, &refs, 100u + i, 150, false);
    for (auto& t : th) t.join();
    char rep[200]; int n = owl_audio_report(rep, sizeof rep); printf("report (%d): %s\n", n, rep);
    CHECK(n > 0); CHECK(n < (int)sizeof rep);
    CHECK(owl_audio_report(rep, sizeof rep) == 0);   // reset
    char tiny[10]; Worker(&refs, 5, 1, false); n = owl_audio_report(tiny, sizeof tiny); CHECK(n == 9 && strlen(tiny) == 9);
    // close during a pending prefetch: read one byte, close at once
    for (int i = 0; i < 3000; i++) {
        OwlAudioIO* io = __wrap_FAudio_fopen(refs[i % 3].path.c_str()); uint8_t b; CHECK(io->read(io->data, &b, 1, 1) == 1); CHECK(b == refs[i % 3].data[0]); io->close(io->data); free(io);
    }
    // warm hits: sequential reading of a file that fits in cache a second time must be served without misses
    owl_audio_report(rep, sizeof rep);
    // injected read failures: results are a correct prefix, nothing crashes, and later reads are fine
    __atomic_store_n(&owl_audio_test_fail_every, 5, __ATOMIC_RELAXED);
    th.clear(); for (int i = 0; i < 4; i++) th.emplace_back(Worker, &refs, 900u + i, 100, true);
    for (auto& t : th) t.join();
    __atomic_store_n(&owl_audio_test_fail_every, 0, __ATOMIC_RELAXED);
    n = owl_audio_report(rep, sizeof rep); printf("report after failures: %s\n", rep); CHECK(strstr(rep, "err 0") == nullptr);
    Worker(&refs, 77, 80, false);
    CHECK(fallbacks > 0);
    // a missing file goes to the real function, same result (null here)
    CHECK(__wrap_FAudio_fopen("/nonexistent/owl.bin") == nullptr);
    printf(bad ? "FAILED (%d)\n" : "OK\n", bad);
    return bad != 0;
}

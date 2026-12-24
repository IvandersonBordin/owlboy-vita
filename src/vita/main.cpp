// PS Vita host: memory setup, log file, runtime hooks and the program entry point. The PC counterpart is src/port/main.cpp.
// The managed code runs on one thread, so the collector is built without thread support. FAudio's own threads call back into managed code
// only to forget a finished sound, which takes a real lock and allocates nothing.
#include "rt/all.h"
#include "rt/prepack.h"
#include "timing.h"
#include "audio_cache.h"
#include <cxxabi.h>
#include <exception>
#include <malloc.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <unistd.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/power.h>
#include <psp2/touch.h>
#include <SDL2/SDL_audio.h>
#include <SDL2/SDL_gamecontroller.h>

// OWL_RELEASE (tools/build_vita.sh with OWL_RELEASE=1, and the builder's kit) leaves out every test tool: the frame report, the load and
// hitch lines, the clocks.txt and env.txt files, the sound measurement. The log then holds the version line, errors and FATAL lines only.
#define DATA "ux0:data/owlboy/"
constexpr unsigned MB = 1024 * 1024;

extern "C" {
// Main memory is 365 MB (ATTRIBUTE2=12): program ~45, this heap (native and managed), 8 stack, 4 Sony libc, the vitaGL pool, SDL and threads.
unsigned int _newlib_heap_size_user = 208 * MB;
unsigned int sceLibcHeapSize = 4 * MB;
int sceUserMainThreadStackSize = 8 * MB;
void* __stack_base__ = nullptr;  // where the collector starts reading the main stack
extern int owl_gl_ram_mb;
extern uint64_t owl_gl_swap_us;

void GC_init(void);
void GC_set_all_interior_pointers(int);
void GC_add_roots(void*, void*);
void GC_set_abort_func(void (*)(const char*));
void GC_set_warn_proc(void (*)(char*, unsigned long));
void GC_set_max_heap_size(size_t);
void GC_set_oom_fn(void* (*)(size_t));
int GC_expand_hp(size_t);
void GC_set_free_space_divisor(unsigned long);
size_t GC_get_heap_size(void);
size_t GC_get_free_bytes(void);
size_t GC_get_total_bytes(void);
unsigned long GC_get_gc_no(void);
void GC_start_performance_measurement(void);
unsigned long GC_get_full_gc_total_time(void);
size_t vglMemFree(int);
}
constexpr size_t kManagedLimit = 152 * MB;
void __RunStaticInit();
namespace rt { void FinishReplaces(const std::string& dir); }
namespace Owlboy { struct Program { static void Main(System::Array1<System::String*>* args); }; }

// ---------------------------------------------------------------- log
// Lines are queued and written by their own thread, because one write to the memory card can take longer than a frame.
static SceUID logFile = -1, logLock = -1, logWriter = -1;
static char queued[32 * 1024], writing[sizeof queued];
static size_t queuedSize;
static unsigned logLost;   // bytes the memory card refused (full, removed): reported in the log once writing works again

static void writeQueued(bool sync) {  // called by the writer thread, and by whoever is about to end the program
    if (logLock < 0) return;              // startLog has not run (or failed): lines stay queued
    static pthread_mutex_t one = PTHREAD_MUTEX_INITIALIZER;
    pthread_mutex_lock(&one);
    sceKernelWaitSema(logLock, 1, nullptr);
    size_t n = queuedSize; memcpy(writing, queued, n); queuedSize = 0;
    sceKernelSignalSema(logLock, 1);
    if (n) {
        int w = logFile >= 0 ? sceIoWrite(logFile, writing, n) : -1;
        if (w < 0 || (size_t)w != n) logLost += w > 0 ? (unsigned)(n - w) : (unsigned)n;
        else if (logLost) {
            char note[64]; int m = snprintf(note, sizeof note, "log: %u bytes lost (write failed)\n", logLost);
            if (sceIoWrite(logFile, note, m) == m) logLost = 0;
        }
    }
    if ((n || sync) && logFile >= 0) sceIoSyncByFd(logFile, 0);
    pthread_mutex_unlock(&one);
}
static int logMain(SceSize, void*) { for (;;) { sceKernelDelayThread(250 * 1000); writeQueued(false); } }
static void startLog() {
    sceIoMkdir("ux0:data", 0777); sceIoMkdir("ux0:data/owlboy", 0777);
    sceIoRemove(DATA "log-old.txt"); sceIoRename(DATA "log.txt", DATA "log-old.txt");
    logFile = sceIoOpen(DATA "log.txt", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
    logLock = sceKernelCreateSema("owl_log", 0, 1, 1, nullptr);
    logWriter = sceKernelCreateThread("owl_log", logMain, 0x10000100 + 20, 16 * 1024, 0, SCE_KERNEL_CPU_MASK_USER_2, nullptr);
    if (logWriter >= 0) sceKernelStartThread(logWriter, 0, nullptr);
}
extern "C" void rt_log(const char* s) {
    char head[32];
    int h = snprintf(head, sizeof head, "%7u ", (unsigned)(sceKernelGetProcessTimeWide() / 1000)), n = strlen(s);
    if (n > 8000) n = 8000;
    for (int tries = 0; tries < 2; tries++) {
        bool locked = logLock >= 0;   // before startLog there is one thread and no semaphore yet: queue without it
        if (locked) sceKernelWaitSema(logLock, 1, nullptr);
        bool fits = queuedSize + h + n + 1 <= sizeof queued;
        if (fits) {
            memcpy(queued + queuedSize, head, h); memcpy(queued + queuedSize + h, s, n);
            queuedSize += h + n; queued[queuedSize++] = '\n';
        }
        if (locked) sceKernelSignalSema(logLock, 1);
        if (fits) return;
        if (!locked) return;   // nothing can drain it yet: this line is dropped
        writeQueued(false);
    }
}
extern "C" void rt_log_flush() { writeQueued(true); }
[[noreturn]] static void die(const char* why) { rt_log(why); rt_log_flush(); sceKernelExitProcess(1); for (;;) {} }
extern "C" [[noreturn]] void rt_undefined(const char* name) {  // build/vita/undefined.S: functions nobody implements
    char text[600]; snprintf(text, sizeof text, "FATAL: call to unimplemented function %s, from %p", name, __builtin_return_address(0));
    die(text);
}

// ---------------------------------------------------------------- hooks the runtime declares
extern "C" {
const char* rt_game_version() { return "1.0.0"; }
const char* rt_base_directory() { return DATA; }
const char* rt_platform_folder(int) { return DATA "user"; }  // the saves, settings and logs of the game
void rt_thread_start(void (*)(void*), void*, void**) { die("FATAL: a managed thread was started"); }
void rt_thread_join(void*) {}

// FNA knows no "PSVita"; the folder and display rules of Linux are the ones that fit. (Linker option --wrap.)
const char* __wrap_SDL_GetPlatform() { return "Linux"; }
// Saves and settings stay inside the game's own folder. The caller frees the text with SDL_free.
char* SDL_strdup(const char*);
char* __wrap_SDL_GetPrefPath(const char*, const char*) { return SDL_strdup(DATA "user/"); }
// FNA3D scales the game's picture to this size. SDL only knows the size the game asked for its window.
void __wrap_SDL_GetWindowSizeInPixels(void*, int* w, int* h) { if (w) *w = 960; if (h) *h = 544; }
// The game reports a fatal error in a message box; the log is enough, and a dialog would need the GPU the game is using.
int __wrap_SDL_ShowSimpleMessageBox(uint32_t, const char* title, const char* message, void*) {
    rt_log("FATAL: game message box:"); rt_log(title); rt_log(message); rt_log_flush();
    return 0;
}

// ---- buttons
// The game picks up, throws and talks with LT and shoots with RT, and changes partner with LB and RB. The handheld has only L and R, so they are
// the triggers, and touching the left or right half of the screen is LB or RB. A PS TV pad has all four and is left alone.
static bool handheld() { static const bool is = !sceKernelIsPSVitaTV(); return is; }
static bool touched(bool right) {
    SceTouchData d{};
    if (sceTouchPeek(SCE_TOUCH_PORT_FRONT, &d, 1) < 1) return false;
    for (unsigned i = 0; i < d.reportNum && i < SCE_TOUCH_MAX_REPORT; i++) if ((d.report[i].x >= 960) == right) return true;
    return false;
}
Uint8 __real_SDL_GameControllerGetButton(SDL_GameController*, int);
Sint16 __real_SDL_GameControllerGetAxis(SDL_GameController*, int);
Uint8 __wrap_SDL_GameControllerGetButton(SDL_GameController* pad, int button) {
    if (handheld() && (button == SDL_CONTROLLER_BUTTON_LEFTSHOULDER || button == SDL_CONTROLLER_BUTTON_RIGHTSHOULDER))
        return touched(button == SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);
    return __real_SDL_GameControllerGetButton(pad, button);
}
Sint16 __wrap_SDL_GameControllerGetAxis(SDL_GameController* pad, int axis) {
    if (handheld() && (axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT || axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT))
        return __real_SDL_GameControllerGetButton(pad, axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT ? SDL_CONTROLLER_BUTTON_LEFTSHOULDER
                                                                                             : SDL_CONTROLLER_BUTTON_RIGHTSHOULDER) ? 32767 : 0;
    return __real_SDL_GameControllerGetAxis(pad, axis);
}

// ---- sound
// FAudio mixes inside SDL's callback and also reads streamed sounds from the memory card there. It asks for 10 ms buffers; a callback that
// takes longer leaves a hole in the sound. With 21 ms the log still showed
// 4 to 9 late callbacks in 5 s, most of them 21-37 ms long, so the buffers are 43 ms here. Every log line says how long mixing took and how loud it was.
static SDL_AudioCallback mixer;
static unsigned mixPeriod;                                // microseconds of sound in one buffer
static volatile unsigned mixWorst, mixLate, mixOver, mixPeak;  // since the last log line; only for the log, so a lost update does not matter
static void measuredMix(void* user, Uint8* out, int bytes) {
    static bool first = true;
    if (first) {
        first = false;
        sceKernelChangeThreadPriority(sceKernelGetThreadId(), 0x10000100 - 30);  // ahead of the game; it sleeps nearly all the time
        sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(), SCE_KERNEL_CPU_MASK_USER_1);  // mixing takes up to 30 of 43 ms: not on the game's core
    }
#ifdef OWL_RELEASE
    mixer(user, out, bytes);
#else
    uint64_t t0 = sceKernelGetProcessTimeWide();
    mixer(user, out, bytes);
    unsigned t = (unsigned)(sceKernelGetProcessTimeWide() - t0), over = 0; float peak = 0;
    if (t > mixWorst) mixWorst = t;
    if (t > mixPeriod) mixLate = mixLate + 1;
    for (const float *p = (const float*)out, *e = p + bytes / 4; p < e; p++) { float v = *p < 0 ? -*p : *p; if (v > peak) peak = v; over += v > 1; }
    if ((unsigned)(peak * 100) > mixPeak) mixPeak = (unsigned)(peak * 100);
    if (over) mixOver = mixOver + over;
#endif
}
SDL_AudioDeviceID __real_SDL_OpenAudioDevice(const char*, int, const SDL_AudioSpec*, SDL_AudioSpec*, int);
SDL_AudioDeviceID __wrap_SDL_OpenAudioDevice(const char* name, int capture, const SDL_AudioSpec* want, SDL_AudioSpec* have, int changes) {
    if (capture || mixer || want->format != AUDIO_F32SYS) return __real_SDL_OpenAudioDevice(name, capture, want, have, changes);
    SDL_AudioSpec w = *want; w.samples = 2048; w.callback = measuredMix;
    mixer = want->callback; mixPeriod = (unsigned)(w.samples * 1000000ull / w.freq);
    SDL_AudioDeviceID id = __real_SDL_OpenAudioDevice(name, capture, &w, have, changes);
#ifndef OWL_RELEASE
    char t[160]; snprintf(t, sizeof t, "sound: %d Hz, %d channels, %d samples a buffer (the game asked for %d)", have->freq, have->channels, have->samples, want->samples);
    rt_log(t);
#endif
    if (!id) mixer = nullptr;
    return id;
}

// ---- loading
// Where a long frame spent its time: the parts of loading are timed on the game's thread, and a frame over a second is written to the log.
struct Part { uint64_t us, bytes; unsigned n; };
static Part ioRead, ioOpen, unpack, create, upload, palette, shader;
static SceUID gameThread;
struct Timed {
    Part& p; uint64_t t0, size;
#ifdef OWL_RELEASE   // the wrapped functions are still linked in, but nothing is measured
    Timed(Part& part, uint64_t bytes = 0) : p(part), t0(0), size(bytes) {}
#else
    Timed(Part& part, uint64_t bytes = 0) : p(part), t0(sceKernelGetProcessTimeWide()), size(bytes) {}
    ~Timed() { if (sceKernelGetThreadId() == gameThread) { p.us += sceKernelGetProcessTimeWide() - t0; p.bytes += size; p.n++; } }
#endif
};
int __real_sceIoRead(SceUID, void*, SceSize);
int __wrap_sceIoRead(SceUID f, void* to, SceSize n) { Timed t(ioRead, n); return __real_sceIoRead(f, to, n); }
SceUID __real_sceIoOpen(const char*, int, SceMode);
static char opened[3][48]; static unsigned openedN;  // the first files a frame opens, named in its log line
SceUID __wrap_sceIoOpen(const char* name, int flags, SceMode mode) {
#ifndef OWL_RELEASE
    if (sceKernelGetThreadId() == gameThread && openedN < 3) {
        const char* b = strrchr(name, '/'); snprintf(opened[openedN++], sizeof opened[0], "%s", b ? b + 1 : name);
    }
#endif
    Timed t(ioOpen); return __real_sceIoOpen(name, flags, mode);
}
System::Array1<uint8_t>* __real_PortPrepacked(int32_t, int32_t, int32_t);  // the same step for a texture of Pack-vita.pak
System::Array1<uint8_t>* __wrap_PortPrepacked(int32_t start, int32_t w, int32_t h) {
    Timed t(unpack); auto* r = __real_PortPrepacked(start, w, h); if (r) t.size = r->length; return r;
}
#define UNPICKLE(prefix) prefix##_ZN4K4os11Compression3LZ410LZ4Pickler8UnpickleEPN6System6Array1IhEEii
System::Array1<uint8_t>* UNPICKLE(__real_)(System::Array1<uint8_t>*, int32_t, int32_t);
System::Array1<uint8_t>* UNPICKLE(__wrap_)(System::Array1<uint8_t>* a, int32_t at, int32_t n) {
    Timed t(unpack); auto* r = UNPICKLE(__real_)(a, at, n); t.size = r->length; return r;
}
void* __real_FNA3D_CreateTexture2D(void*, int, int32_t, int32_t, int32_t, uint8_t);
void* __wrap_FNA3D_CreateTexture2D(void* d, int format, int32_t w, int32_t h, int32_t levels, uint8_t target) {
    Timed t(create); return __real_FNA3D_CreateTexture2D(d, format, w, h, levels, target);
}
void __real_FNA3D_SetTextureData2D(void*, void*, int32_t, int32_t, int32_t, int32_t, int32_t, void*, int32_t);
void __wrap_FNA3D_SetTextureData2D(void* d, void* tex, int32_t x, int32_t y, int32_t w, int32_t h, int32_t level, void* data, int32_t n) {
    Timed t(upload, n); __real_FNA3D_SetTextureData2D(d, tex, x, y, w, h, level, data, n);
}
int __real_OwlGL_UploadPalette(int, int, const void*);
int __wrap_OwlGL_UploadPalette(int w, int h, const void* pixels) { Timed t(palette, (uint64_t)w * h * 4); return __real_OwlGL_UploadPalette(w, h, pixels); }
void* __real_shark_compile_shader_extended(const char*, uint32_t*, int, int, int32_t, int32_t, int32_t);
void* __wrap_shark_compile_shader_extended(const char* text, uint32_t* size, int type, int opt, int32_t a, int32_t b, int32_t c) {
    Timed t(shader); return __real_shark_compile_shader_extended(text, size, type, opt, a, b, c);
}
static size_t glFree[3];  // GPU pools, read after each load
#ifndef OWL_RELEASE
static void longFrame(uint64_t us) {  // called once per frame
    static unsigned long gcBefore; unsigned long gc = GC_get_full_gc_total_time();
    if (us > 150000) {  // a load, or a hitch the player feels
        auto ms = [](const Part& p) { return (unsigned)(p.us / 1000); }; auto mb = [](const Part& p) { return (unsigned)(p.bytes >> 20); };
        unsigned known = ms(ioRead) + ms(ioOpen) + ms(unpack) + ms(create) + ms(upload) + ms(shader) + (unsigned)(gc - gcBefore);
        char t[560];
        int k = snprintf(t, sizeof t, "%s: %u ms | read %u ms, %u calls, %u MB | open %u ms, %u | unpack %u ms, %u, %u MB | create %u ms, %u | upload %u ms, %u MB (palette %u ms, %u) | shaders %u ms, %u | gc %u ms | rest %d ms",
                 us > 1000000 ? "load" : "hitch", (unsigned)(us / 1000), ms(ioRead), ioRead.n, mb(ioRead), ms(ioOpen), ioOpen.n, ms(unpack), unpack.n, mb(unpack), ms(create), create.n,
                 ms(upload), mb(upload), ms(palette), palette.n, ms(shader), shader.n, (unsigned)(gc - gcBefore), (int)(us / 1000) - (int)known);
        for (unsigned i = 0; i < openedN && k > 0 && k < (int)sizeof t; i++) k += snprintf(t + k, sizeof t - k, "%s%s", i ? ", " : " | opened ", opened[i]);
        rt_log(t);
        if (us > 1000000) for (int i = 0; i < 3; i++) glFree[i] = vglMemFree(i);  // the screen is still for a load anyway
    }
    openedN = 0; gcBefore = gc; ioRead = ioOpen = unpack = create = upload = palette = shader = Part{};
}
#endif

// Where a normal frame goes. The game updates 60 times a second whatever happens, so a slow frame is followed by one with two or three updates.
// An update is counted by its one call to the audio engine; drawing begins with the first clear after the swap.
static uint64_t swapEnd, drawStart, updateTime, drawTime; static unsigned updates;
uint32_t __real_FACTAudioEngine_DoWork(void*);
uint32_t __wrap_FACTAudioEngine_DoWork(void* engine) { updates++; return __real_FACTAudioEngine_DoWork(engine); }
void __real_FNA3D_Clear(void*, int, void*, float, int32_t);
void __wrap_FNA3D_Clear(void* d, int what, void* colour, float depth, int32_t stencil) {
#ifndef OWL_RELEASE
    if (!drawStart) { drawStart = sceKernelGetProcessTimeWide(); if (swapEnd) updateTime += drawStart - swapEnd; }
#endif
    __real_FNA3D_Clear(d, what, colour, depth, stencil);
}
#ifdef OWL_RELEASE
void owl_before_swap() {}
#else
void owl_before_swap() { if (drawStart) drawTime += sceKernelGetProcessTimeWide() - drawStart; drawStart = 0; }
#endif

// Once per frame, from the buffer swap: a line every 5 seconds says how the frames went and how much memory is left.
#ifdef OWL_RELEASE
void owl_frame() {   // only keeps the screen and the console awake
    static uint64_t lastTick;
    uint64_t now = sceKernelGetProcessTimeWide();
    if (now - lastTick >= 5000000) { lastTick = now; sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DEFAULT); }
}
#else
void owl_frame() {
    static uint64_t last, since, worst, slow, missed, busy, swapBefore; static unsigned frames, total; static size_t bytes;
    uint64_t now = sceKernelGetProcessTimeWide();
    total++; swapEnd = now; owl_timing_frame(total);
    if (total == 1) { last = since = now; swapBefore = owl_gl_swap_us; rt_log("first frame"); return; }
    uint64_t t = now - last, waited = owl_gl_swap_us - swapBefore; last = now; swapBefore = owl_gl_swap_us;
    longFrame(t); frames++; busy += t > waited ? t - waited : 0; if (t > worst) worst = t; if (t > 34000) slow++; if (t > 20000) missed++;  // over 20 ms: the frame missed a 60 Hz refresh, which a player can see
    if (now - since < 5000000) return;
    sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DEFAULT);
    // mallinfo walks the C heap: done every 6th line (30 s). vglMemFree stalled a frame by 80-118 ms (session 11), so the GPU pools are read after a load.
    static unsigned reports; static struct mallinfo m; static SceKernelFreeMemorySizeInfo f;
    uint64_t r0 = sceKernelGetProcessTimeWide(), r1 = r0, r2 = r0;
    if (reports++ % 6 == 0) {
        f.size = sizeof f; sceKernelGetFreeMemorySize(&f);
        m = mallinfo(); r1 = sceKernelGetProcessTimeWide();
        r2 = r1;
        char power[120];  // the clocks actually running (a plugin may change them) and the battery, every 30 seconds
        snprintf(power, sizeof power, "power: cpu %d bus %d gpu %d xbar %d MHz, battery %d.%02d C, %d mV", scePowerGetArmClockFrequency(),
                 scePowerGetBusClockFrequency(), scePowerGetGpuClockFrequency(), scePowerGetGpuXbarClockFrequency(),
                 scePowerGetBatteryTemp() / 100, scePowerGetBatteryTemp() % 100, scePowerGetBatteryVolt());
        rt_log(power);
    }
    size_t all = GC_get_total_bytes();
    char text[360];
    snprintf(text, sizeof text, "frame %u: %u.%u fps, busy %u.%u ms, worst %u ms, over 20 ms %u, over 34 ms %u of %u | managed %u of %u MB, %u KB/frame, %u gcs %u ms | malloc %u of %u MB | gl free video %u main %u contig %u MB | system free %u MB | battery %d%%",
             total, (unsigned)(frames * 10000000ull / (now - since) / 10), (unsigned)(frames * 10000000ull / (now - since) % 10),
             (unsigned)(busy / frames / 1000), (unsigned)(busy / frames / 100 % 10), (unsigned)(worst / 1000), (unsigned)missed, (unsigned)slow, frames,
             (unsigned)((GC_get_heap_size() - GC_get_free_bytes()) / MB), (unsigned)(GC_get_heap_size() / MB), (unsigned)((all - bytes) / frames / 1024),
             (unsigned)GC_get_gc_no(), (unsigned)GC_get_full_gc_total_time(), (unsigned)(m.uordblks / MB), (unsigned)(m.arena / MB),
             (unsigned)(glFree[0] / MB), (unsigned)(glFree[1] / MB), (unsigned)(glFree[2] / MB), (unsigned)(f.size_user / MB), scePowerGetBatteryLifePercent());
    rt_log(text);
    if (mixer) {
        snprintf(text, sizeof text, "sound: slowest mix %u.%u ms of %u, late %u, peak %u%%, %u samples too loud", mixWorst / 1000, mixWorst / 100 % 10, mixPeriod / 1000, mixLate, mixPeak, mixOver);
        mixWorst = mixLate = mixPeak = mixOver = 0;
        rt_log(text);
    }
    static char parts[900];
    int n = snprintf(parts, sizeof parts, "parts: %u.%02u updates a frame, %u.%u ms each, drawing %u.%u ms, swap %u.%u ms | ", updates / frames, updates * 100 / frames % 100,
                     (unsigned)(updateTime / (updates ? updates : 1) / 1000), (unsigned)(updateTime / (updates ? updates : 1) / 100 % 10), (unsigned)(drawTime / frames / 1000),
                     (unsigned)(drawTime / frames / 100 % 10), (unsigned)(((now - since) - busy) / frames / 1000), (unsigned)(((now - since) - busy) / frames / 100 % 10));
    uint64_t r3 = sceKernelGetProcessTimeWide();
    owl_timing_report(parts + n, sizeof parts - n); rt_log(parts);
    if (owl_audio_report(text, sizeof text)) rt_log(text);
    uint64_t r4 = sceKernelGetProcessTimeWide();
    snprintf(text, sizeof text, "report: %u us (mallinfo %u, gl free %u, parts and audio %u)", (unsigned)(r4 - r0), (unsigned)(r1 - r0), (unsigned)(r2 - r1), (unsigned)(r4 - r3));
    rt_log(text);
    updateTime = drawTime = 0; updates = 0;
    since = now; worst = slow = missed = busy = 0; frames = 0; bytes = all;
}
#endif
}

// ---------------------------------------------------------------- start
static void gcAbort(const char* m) { if (m) { rt_log("FATAL: collector:"); rt_log(m); rt_log_flush(); } }
static void gcWarn(char* m, unsigned long a) { char t[300]; snprintf(t, sizeof t, m, a); rt_log(t); }
static void* outOfMemory(size_t n) {
    char t[160]; struct mallinfo m = mallinfo();
    snprintf(t, sizeof t, "out of memory: %u KB asked, managed heap %u MB, %u MB free in it, malloc %u MB", (unsigned)(n >> 10),
             (unsigned)(GC_get_heap_size() / MB), (unsigned)(GC_get_free_bytes() / MB), (unsigned)(m.uordblks / MB));
    rt_log(t);
    return nullptr;
}
[[noreturn]] static void onTerminate() {
    if (std::type_info* t = abi::__cxa_current_exception_type()) { rt_log("FATAL: exception nobody caught:"); rt_log(t->name()); }
    die("FATAL: terminate");
}
// Constructors of global objects may already allocate managed memory, so this runs before all of them.
__attribute__((constructor(101))) static void early() {
    startLog();
    SceKernelThreadInfo t{}; t.size = sizeof t;
    sceKernelGetThreadInfo(sceKernelGetThreadId(), &t);
    __stack_base__ = (char*)t.stack + t.stackSize;
    GC_set_abort_func(gcAbort); GC_set_warn_proc(gcWarn);
    GC_set_all_interior_pointers(1);  // an interface pointer points inside its object
    GC_init();
    GC_start_performance_measurement();
    SceKernelModuleInfo m{}; m.size = sizeof m;  // global variables: the writable parts of this program
    if (sceKernelGetModuleInfo(sceKernelGetModuleIdByAddr((void*)&__stack_base__), &m) < 0) die("FATAL: no module information");
    for (auto& s : m.segments) if (s.memsz && (s.perms & 2)) GC_add_roots(s.vaddr, (char*)s.vaddr + s.memsz);
    GC_set_max_heap_size(kManagedLimit);
    GC_set_oom_fn(outOfMemory);
    GC_expand_hp(128 * MB);  // levels reached 80 and play reached 95 before a collection (0.3 s); a bigger start leaves the collections to the loads, which collect anyway. Growing later is slow and shares sbrk with malloc, which other threads call
    GC_set_free_space_divisor(2);  // collect after about as much allocation as live data (default 3: two thirds of it), so collections in play are half as frequent
}

#ifndef OWL_VERSION
#define OWL_VERSION "0.1.0 beta"
#endif
int main() {
    // ux0:data/owlboy/clocks.txt, if present, holds four numbers (cpu bus gpu xbar MHz) to try other clocks without a new build
    // GPU at 166, not 222: the lava ran 42 fps at both (the limit is memory, not the GPU clock), and all four GPU crashes of 2026-12-23 came at 222
    int clk[4] = { 444, 222, 166, 166 };
#ifndef OWL_RELEASE
    if (FILE* f = fopen(DATA "clocks.txt", "r")) { int v[4]; if (fscanf(f, "%d %d %d %d", &v[0], &v[1], &v[2], &v[3]) == 4) memcpy(clk, v, sizeof clk); fclose(f); }
    setenv("OWL_DEV", "1", 1);  // the test shortcuts and switches of the game code (SpriteHandler.PortDev)
#endif
    scePowerSetArmClockFrequency(clk[0]); scePowerSetBusClockFrequency(clk[1]); scePowerSetGpuClockFrequency(clk[2]); scePowerSetGpuXbarClockFrequency(clk[3]);
    std::set_terminate(onTerminate);
    char text[200];
    snprintf(text, sizeof text, "Owlboy build " OWL_VERSION " " __DATE__ " " __TIME__ ", cpu %d bus %d gpu %d xbar %d MHz, main at %p", scePowerGetArmClockFrequency(),
             scePowerGetBusClockFrequency(), scePowerGetGpuClockFrequency(), scePowerGetGpuXbarClockFrequency(), (void*)main);
    rt_log(text);
#ifndef OWL_RELEASE
    // ux0:data/owlboy/env.txt: lines NAME=VALUE (empty lines and # comments ignored) become environment variables, to switch test options without a new build
    if (FILE* f = fopen(DATA "env.txt", "r")) {
        char line[256];
        while (fgets(line, sizeof line, f)) {
            char* s = line; while (*s == ' ' || *s == '\t') s++;
            size_t n = strlen(s); while (n && (s[n - 1] == '\n' || s[n - 1] == '\r' || s[n - 1] == ' ')) s[--n] = 0;
            char* eq = strchr(s, '=');
            if (!n || *s == '#' || !eq || eq == s) continue;
            *eq = 0; setenv(s, eq + 1, 1);
            char note[300]; snprintf(note, sizeof note, "env: %s=%s", s, eq + 1); rt_log(note);
        }
        fclose(f);
    }
#endif
    if (chdir(DATA) || access(DATA "Data/versioninfo.txt", F_OK)) die("FATAL: the game files are missing: copy the game's Data folder to " DATA);
    if (access("ur0:data/libshacccg.suprx", F_OK) && access("ur0:data/external/libshacccg.suprx", F_OK))
        die("FATAL: the shader compiler ur0:data/libshacccg.suprx is missing on this console");
    sceIoMkdir(DATA "user", 0777);
    rt::FinishReplaces(DATA "user");  // a save that was cut off by switching the console off
    setenv("HOME", DATA "user", 1); setenv("XDG_DATA_HOME", DATA "user", 1); setenv("OWL_RES", DATA "res", 1);
    setenv("SDL_TOUCH_MOUSE_EVENTS", "0", 1);  // a touch is LB or RB, not a mouse click as well
    owl_gl_ram_mb = 32; gameThread = sceKernelGetThreadId(); owl_audio_mark_game_thread();
    sceKernelChangeThreadCpuAffinityMask(gameThread, SCE_KERNEL_CPU_MASK_USER_0);  // sound has core 1, the log and vitaGL's clean-up core 2
    rt::PrepackStart(DATA "Data/Textures/Pack-vita.pak");  // 33 MB of the memory no heap uses, read by core 2
    try {
        __RunStaticInit();
        rt_log("static init done");
        Owlboy::Program::Main(System::Array1<System::String*>::New(0));
        rt_log("the game ended");
    } catch (System::Exception* e) {
        rt::LogException("FATAL: unhandled", e);
    }
    rt::WaitForFileWrites();  // a save queued just before the exit must reach the card
    rt_log_flush();
    sceKernelExitProcess(0);
}

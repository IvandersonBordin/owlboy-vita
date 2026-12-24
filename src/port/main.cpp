// Linux host: runtime hooks, GC thread setup, fault handling and the program entry point.
#include "rt/all.h"
#include <cxxabi.h>
#include <dlfcn.h>
#include <elf.h>
#include <link.h>
#include <execinfo.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <ucontext.h>
#include <unistd.h>

extern "C" {
struct GC_stack_base { void* mem_base; void* pad; };
void GC_set_all_interior_pointers(int);
void GC_allow_register_threads(void);
int GC_get_stack_base(GC_stack_base*);
int GC_register_my_thread(const GC_stack_base*);
int GC_unregister_my_thread(void);
}
void __RunStaticInit();
namespace Owlboy { struct Program { static void Main(System::Array1<System::String*>* args); }; }

// ---------------------------------------------------------------- hooks the runtime declares
extern "C" {
void rt_log(const char* s) { fprintf(stderr, "%s\n", s); fflush(stderr); }
void rt_log_flush() { fflush(stderr); }
const char* rt_game_version() { return getenv("OWL_VERSION") ? getenv("OWL_VERSION") : "1.0.0"; }
const char* rt_base_directory() {  // the game folder is the working directory, with a trailing slash
    static std::string d;
    if (d.empty()) { char b[4096]; d = getcwd(b, sizeof b) ? b : "."; if (d.back() != '/') d += '/'; }
    return d.c_str();
}
const char* rt_platform_folder(int folder) {  // Environment.SpecialFolder: 26 ApplicationData, 28 LocalApplicationData
    static std::string home, data;
    if (home.empty()) { const char* h = getenv("HOME"); home = h ? h : "."; data = home + "/.local/share"; }
    return (folder == 26 || folder == 28) ? data.c_str() : home.c_str();
}
}

// Threads must be known to the collector before they touch managed memory.
struct ThreadStart { void (*fn)(void*); void* arg; };
static void* threadEntry(void* p) {
    ThreadStart s = *(ThreadStart*)p; free(p);
    GC_stack_base b; GC_get_stack_base(&b); GC_register_my_thread(&b);
    extern void installAltStack(); installAltStack();
    s.fn(s.arg);
    GC_unregister_my_thread();
    return nullptr;
}
extern "C" void rt_thread_start(void (*fn)(void*), void* arg, void** handle) {
    auto* s = (ThreadStart*)malloc(sizeof(ThreadStart)); *s = {fn, arg};
    auto* t = (pthread_t*)malloc(sizeof(pthread_t));
    if (pthread_create(t, nullptr, threadEntry, s)) { rt_log("FATAL: pthread_create failed"); _exit(72); }
    *handle = t;
}
extern "C" void rt_thread_join(void* handle) { pthread_join(*(pthread_t*)handle, nullptr); free(handle); }

// ---------------------------------------------------------------- faults
// The handler runs on an alternate stack, so a stack overflow is still reported. Throwing from it is fine on Linux:
// the unwinder walks through the kernel signal frame (glibc's __restore_rt has CFI) to the faulting frame, and the
// landing pad resumes on the original stack. The signal stays unblocked (SA_NODEFER), so later faults are caught too.
void installAltStack() {
    static thread_local bool done = false;
    if (done) return;
    done = true;
    size_t size = 256 * 1024;
    stack_t ss = {malloc(size), 0, size};
    sigaltstack(&ss, nullptr);
}
static void symbolize(const char* prefix, void* addr) {
    Dl_info di;
    if (addr && dladdr(addr, &di) && di.dli_sname) {
        int st = 0; char* dem = abi::__cxa_demangle(di.dli_sname, nullptr, nullptr, &st);
        fprintf(stderr, "%s%s+0x%lx\n", prefix, st == 0 && dem ? dem : di.dli_sname, (unsigned long)((char*)addr - (char*)di.dli_saddr));
        free(dem);
    } else fprintf(stderr, "%s%p\n", prefix, addr);
}
static void fatal(int code) {
    void* bt[40]; int n = backtrace(bt, 40);
    backtrace_symbols_fd(bt, n, 2);
    fflush(stderr); _exit(code);
}
static void onFault(int sig, siginfo_t* si, void* uc_) {
    auto* uc = (ucontext_t*)uc_;
    uintptr_t addr = (uintptr_t)si->si_addr, pc = 0, sp = 0;
#if defined(__x86_64__)
    pc = uc->uc_mcontext.gregs[REG_RIP]; sp = uc->uc_mcontext.gregs[REG_RSP];
#elif defined(__aarch64__)
    pc = uc->uc_mcontext.pc; sp = uc->uc_mcontext.sp;
#endif
    if (pc == 0) {  // call through a null function pointer: the return address is on top of the stack
        void* ret = sp ? *(void**)sp : nullptr;
        fprintf(stderr, "FATAL: call to unimplemented function, called from ");
        symbolize("", (char*)ret - 1);
        fatal(70);
    }
    if (addr < 65536) throw System::NewEx<System::NullReferenceException>();
    fprintf(stderr, "FATAL: segfault at %p (pc %p)\n", (void*)addr, (void*)pc);
    symbolize("  in ", (void*)pc);
    fatal(71);
}
static void installFaultHandler() {
    installAltStack();
    struct sigaction sa = {};
    sa.sa_sigaction = onFault;
    sa.sa_flags = SA_SIGINFO | SA_NODEFER | SA_ONSTACK;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGSEGV, &sa, nullptr);  // a handler Boehm may have installed is replaced: it is not needed without VDB
    sigaction(SIGBUS, &sa, nullptr);
}

// ---------------------------------------------------------------- unimplemented functions
// With lazy binding ld.so aborts ("symbol lookup error") on the first call to a symbol nobody defines. Point those PLT
// slots at address 0 instead, so the call faults with pc == 0 and onFault names the caller. Only function (PLT)
// references of the executable are handled; the linker reports the unresolved ones.
static int nullifyUndefinedPlt() {
#if defined(__x86_64__) || defined(__aarch64__)
    ElfW(Rela)* rel = nullptr; ElfW(Sym)* sym = nullptr; const char* str = nullptr; size_t size = 0;
    for (ElfW(Dyn)* d = _DYNAMIC; d->d_tag != DT_NULL; d++) {
        if (d->d_tag == DT_JMPREL) rel = (ElfW(Rela)*)d->d_un.d_ptr;
        else if (d->d_tag == DT_PLTRELSZ) size = d->d_un.d_val;
        else if (d->d_tag == DT_SYMTAB) sym = (ElfW(Sym)*)d->d_un.d_ptr;
        else if (d->d_tag == DT_STRTAB) str = (const char*)d->d_un.d_ptr;
    }
    int n = 0;
    if (!rel || !sym || !str) return 0;
    for (size_t i = 0; i < size / sizeof(ElfW(Rela)); i++) {
        ElfW(Sym)& s = sym[ELF64_R_SYM(rel[i].r_info)];
        if (s.st_shndx != SHN_UNDEF || ELF64_ST_BIND(s.st_info) == STB_WEAK || dlsym(RTLD_DEFAULT, str + s.st_name)) continue;
        *(void**)rel[i].r_offset = nullptr;  // the slot is in .got.plt, writable with lazy binding
        n++;
    }
    return n;
#else
    return 0;
#endif
}

// ---------------------------------------------------------------- entry
int main(int argc, char** argv) {
    GC_set_all_interior_pointers(1);  // an interface pointer points inside its object; must come before GC_init
    rt::Init();
    GC_allow_register_threads();
    installFaultHandler();  // after GC init
    nullifyUndefinedPlt();
    try {
        __RunStaticInit();
        Owlboy::Program::Main(System::Array1<System::String*>::New(0));
    } catch (System::Exception* e) {
        rt::LogException("FATAL: unhandled", e);
        rt_log_flush();
        return 1;
    }
    return 0;
}

// The game reports a fatal error in an SDL message box, which would wait for a click. The executable's definition wins over SDL's.
extern "C" int SDL_ShowSimpleMessageBox(uint32_t, const char* title, const char* message, void*) {
    std::fprintf(stderr, "FATAL: game message box \"%s\": %s\n", title, message);
    rt_log_flush();
    _exit(72);
}

// The probe asks for the managed heap by Mono's names, so both builds fill the same columns.
extern "C" size_t GC_get_heap_size(void);
extern "C" size_t GC_get_free_bytes(void);
extern "C" int64_t mono_gc_get_heap_size() { return (int64_t)GC_get_heap_size(); }
extern "C" int64_t mono_gc_get_used_size() { return (int64_t)(GC_get_heap_size() - GC_get_free_bytes()); }

// Saving as the game does it (SaveGameManager.SaveToPath), with a full disk and with the program dying at every step of File.Replace.
// Usage: saving <empty folder>. The folder must not be on a file system without /dev/full next to it (Linux only).
#include "rt/all.h"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <sys/wait.h>
#include <unistd.h>
namespace fs = std::filesystem;
using namespace System; using namespace System::IO;
namespace rt { void FinishReplaces(const std::string& dir); }
extern "C" void rt_log(const char* s) { printf("  log: %s\n", s); }
extern "C" void rt_log_flush() {}
extern "C" const char* rt_game_version() { return "1"; }
extern "C" const char* rt_base_directory() { return "./"; }
extern "C" const char* rt_platform_folder(int) { return "."; }
extern "C" void rt_thread_start(void (*f)(void*), void* a, void**) { f(a); }
extern "C" void rt_thread_join(void*) {}
static int dieAfter = -1;  // the program ends right after this many renames and removes
static void step() { if (dieAfter >= 0 && dieAfter-- == 0) _exit(9); }
extern "C" int __real_rename(const char*, const char*); extern "C" int __real_remove(const char*);
extern "C" int __wrap_rename(const char* a, const char* b) { step(); return __real_rename(a, b); }
extern "C" int __wrap_remove(const char* a) { step(); return __real_remove(a); }
static String* S(const std::string& s) { return String::FromUtf8(s.c_str()); }
static std::string get(const fs::path& p) { std::ifstream f(p); return {std::istreambuf_iterator<char>(f), {}}; }
static void put(const fs::path& p, const std::string& t) { std::ofstream(p) << t; }
static int bad = 0;
static void check(bool ok, const std::string& what) { if (!ok) { bad++; printf("FAILED: %s\n", what.c_str()); } }
static void save(const std::string& f, const std::string& text) {  // SaveToPath without its error messages
    { auto* s = File::Open(S(f + ".temp"), FileMode::Create); Finally close([&] { s->Dispose(); }); s->writeRaw((const uint8_t*)text.data(), (int32_t)text.size()); }
    if (!File::Exists(S(f))) File::Move(S(f + ".temp"), S(f));
    else { File::Delete(S(f + ".bak")); File::Replace(S(f + ".temp"), S(f), S(f + ".bak")); }
}
int main(int, char** v) {
    rt::Init(); fs::path d = v[1]; std::string f = (d / "Saves" / "save1.sav").string(); fs::create_directories(d / "Saves");
    const std::string one(200000, '1'), two(200000, '2'), three(200000, '3');
    save(f, one); check(get(f) == one, "first save");
    save(f, two); check(get(f) == two && get(f + ".bak") == one, "second save and its backup");
    check(!fs::exists(f + ".temp") && !fs::exists(f + ".new"), "nothing left behind");
    int steps = 0;
    for (;; steps++) {  // die after 0, 1, 2 ... steps; afterwards a complete save must be there, and saving must work again
        for (auto& e : fs::directory_iterator(d / "Saves")) fs::remove(e.path());
        put(f, one); put(f + ".bak", "older"); fflush(stdout);
        pid_t p = fork(); if (!p) { dieAfter = steps; save(f, two); _exit(0); }
        int st; waitpid(p, &st, 0); bool finished = WIFEXITED(st) && WEXITSTATUS(st) == 0;
        check(finished || WEXITSTATUS(st) == 9, "unexpected end at step " + std::to_string(steps));
        rt::FinishReplaces(d.string());
        std::string now = get(f); check(now == one || now == two, "a complete save after dying at step " + std::to_string(steps));
        printf("died after %d steps: %s save\n", steps, finished ? "(finished) new" : now == two ? "new" : now == one ? "old" : "NO");
        save(f, three); check(get(f) == three, "saving again after step " + std::to_string(steps));
        if (finished) break;
    }
    for (int size : {10, 200000}) {  // /dev/full: a small text fails in Close, a large one in Write
        bool caught = false;
        try { auto* s = New<FileStream>(S("/dev/full"), FileMode::Open, FileAccess::Write); Finally close([&] { s->Dispose(); }); std::string t(size, 'x'); s->writeRaw((const uint8_t*)t.data(), size); }
        catch (IOException*) { caught = true; }
        check(caught, "full disk with " + std::to_string(size) + " bytes");
    }
    printf("%s, %d steps\n", bad ? "FAILED" : "all passed", steps);
    return bad != 0;
}

// Number texts, HashSet order and lazy queries as the game's Mono gives them: compare the output with that of numbers.cs.
// Also TimeSpan (rounding, Total*) and integer division. Build after tools/build_pc.sh, from the repository root (GC = the bdwgc folder):
//   g++ -std=gnu++20 -O1 -pthread -no-pie -fwrapv -fno-strict-aliasing -Isrc/runtime/include -Ibuild/portinc -Ibuild/gen/src -I$GC/include \
//     src/runtime/tests/numbers.cpp build/pc/rt/{core,misc,extra,io,gc}.o -ldl -Wl,--unresolved-symbols=ignore-in-object-files -o numbers
// The expected lines: numbers.cs compiled against the game's mscorlib and run in its Mono (as tools/bench_pc.sh does).
#include "rt/all.h"
#include "rt/linq.h"
#include <cmath>
#include <cstdio>
#include <string>
using namespace System; using namespace System::Collections::Generic; using System::Linq::Enumerable;
extern "C" void rt_log(const char*) {}
extern "C" void rt_log_flush() {}
extern "C" const char* rt_game_version() { return "1"; }
extern "C" const char* rt_base_directory() { return "./"; }
extern "C" const char* rt_platform_folder(int) { return "."; }
extern "C" void rt_thread_start(void (*f)(void*), void* a, void**) { f(a); }
extern "C" void rt_thread_join(void*) {}
static std::string u(String* s) { std::string r; for (int32_t i = 0; i < s->length; i++) r.push_back((char)s->chars[i]); return r; }
template <class T> static std::string F(T v, const char16_t* f) { int n = 0; while (f[n]) n++; return " " + u(Format(v, f, n)); }
static std::string join(Array1<String*>* a) { std::string r; for (auto* s : *a) r += " " + u(s); return r; }
int main() {
    rt::Init(); setvbuf(stdout, nullptr, _IOFBF, 1 << 16);
    const float inf = INFINITY;
    for (float v : {0.f, 10.f, 100.f, -20.f, 1.f / 3, 0.1f, 1.5f, 123456.7f, 1234567.f, 12345678.f, 1e7f, 1.5e20f, 1e-4f, 1e-5f, -1.25e-7f, 16777216.f, 0.5f, 99.995f, (float)NAN, inf, -inf, 2.5f, -0.04f, 0.125f, 59.999f, 3.14159274f, 1e6f, 9999999.f})
        puts(("f " + u(ToStr(v)) + F(v, u"F2") + F(v, u"0.00") + F(v, u"0.#") + F(v, u"F0") + F(v, u"00.0")).c_str());
    for (double v : {0., 10., 100., -20., 1.0 / 3, 0.1, 0.125, 0.375, 2.675, 1e15, 1e14, 123456789012345678., 1e-4, 1e-5, 1.0 / 60, 59.995, 999.995, 0.004, 0.005, -0.004, 1e300, (double)NAN, M_PI, 1e16 / 3})
        puts(("d " + u(ToStr(v)) + F(v, u"F2") + F(v, u"0.00") + F(v, u"0.#") + F(v, u"F0") + F(v, u"N1")).c_str());
    auto* r = New<Random>(1);
    for (int i = 0; i < 20000; i++) { double a = r->NextDouble() - 0.5, v = a * std::pow(10, r->Next(0, 9)); puts(("r " + u(ToStr((float)v)) + " " + u(ToStr(v)) + F(v, u"F2") + F((float)v, u"F1")).c_str()); }
    auto* h = New<HashSet<String*>>(); for (auto* s : {u"A", u"B", u"C"}) h->Add(String::FromUtf16(s, 1));
    auto S = [](const char16_t* s) { int n = 0; while (s[n]) n++; return String::FromUtf16(s, n); };
    h->Remove(S(u"A")); h->Remove(S(u"B")); h->Remove(S(u"C")); h->Add(S(u"D")); h->Add(S(u"E")); h->Add(S(u"F")); puts(("h" + join(h->ToArray())).c_str());
    h->Remove(S(u"E")); h->Remove(S(u"D")); h->Add(S(u"G")); h->Add(S(u"H")); h->Add(S(u"I")); puts(("h" + join(h->ToArray())).c_str());
    for (double v : {(double)(1.0f / 60), 1.0 / 60, 0.35, 1.0 / 3, 0.0004, 0.0005, 0.0006, -0.35, -0.0005, 2.5e-4, 12345.6789})
        printf("ts %lld %lld %lld %lld %lld\n", (long long)TimeSpan::FromSeconds(v).ticks, (long long)TimeSpan::FromMilliseconds(v * 1000).ticks,
               (long long)TimeSpan::FromMinutes(v / 60).ticks, (long long)TimeSpan::FromHours(v / 3600).ticks, (long long)TimeSpan::FromDays(v / 86400).ticks);
    auto bits = [](double d) { long long b; memcpy(&b, &d, 8); return b; };
    auto* r2 = New<Random>(7);
    for (int i = 0; i < 2000; i++) { int64_t t = (int64_t)(r2->NextDouble() * 1e12); TimeSpan s(t); printf("tt %lld %lld %lld %lld %lld %lld\n", (long long)t, bits(s.get_TotalSeconds()),
        bits(s.get_TotalMilliseconds()), bits(s.get_TotalMinutes()), bits(s.get_TotalHours()), bits(s.get_TotalDays())); }
    auto D = [](auto f) -> std::string { try { return std::to_string(f()); } catch (DivideByZeroException*) { return "DivideByZeroException"; } catch (OverflowException*) { return "OverflowException"; } };
    for (int32_t x : {7, -7, INT32_MIN, INT32_MAX, 0}) for (int32_t y : {2, -2, -1, 0, 3})
        printf("dv %d %d %s %s\n", x, y, D([&] { return IDiv(x, y); }).c_str(), D([&] { return IRem(x, y); }).c_str());
    auto* l = New<List<Object*>>(); l->Add(S(u"a")); l->Add(box(1)); l->Add(S(u"bb")); static int calls = 0;
    auto* q = Enumerable::Select<String*, String*>(Enumerable::Where<String*>(Enumerable::OfType<String*, Object*>(l), Fn<bool(String*)>::Make([](String* s) { calls++; return s->length < 3; })), Fn<String*(String*)>::Make([](String* s) { return String::Concat(s, s); }));
    printf("q %d\n", calls); l->Add(S(u"c")); l->Add(S(u"ddd")); std::string t = join(Enumerable::ToArray(q)); printf("q%s %d\n", t.c_str(), calls);
    l->RemoveAt(0); t = join(Enumerable::ToArray(q)); int c1 = calls; std::string first = u(Enumerable::First(q)); int c2 = calls; printf("q%s %d %s %d %d\n", t.c_str(), c1, first.c_str(), c2, Enumerable::Count(q));
}

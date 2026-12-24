// Which kinds of objects the game's update spends its time on: every 16th frame the animators of each sprite are timed one by one, and owl_frame
// (main.cpp) writes the most expensive ones to the log. The linker sends Sprite.Update here (tools/link_vita.py); other frames go straight to it.
#include <algorithm>
#include <stdio.h>
#include <psp2/kernel/processmgr.h>
#include "timing.h"

bool owl_timing;
static struct Kind { System::Type* type; unsigned us, calls; } kinds[512];
static unsigned frames, nested;  // nested: time of updates called from inside another one, not counted twice

static void add(System::Type* type, unsigned us) {
    for (size_t i = ((uintptr_t)type >> 4) % 512, n = 0; n < 512; i = (i + 1) % 512, n++) {
        if (!kinds[i].type) kinds[i].type = type;
        if (kinds[i].type == type) { kinds[i].us += us; kinds[i].calls++; return; }
    }
}
extern "C" void __real__ZN6Owlboy6Sprite6UpdateEd(Owlboy::Sprite*, double);
extern "C" void __wrap__ZN6Owlboy6Sprite6UpdateEd(Owlboy::Sprite* self, double seconds) {
    if (!owl_timing) return __real__ZN6Owlboy6Sprite6UpdateEd(self, seconds);
    for (int32_t i = 0; i < self->SpriteAnimators->get_Count(); i++) {
        auto* a = self->SpriteAnimators->get_Item(i); unsigned before = nested; uint32_t t0 = sceKernelGetProcessTimeLow();
        a->Update(self);
        unsigned t = sceKernelGetProcessTimeLow() - t0, inside = nested - before;
        add(a->GetType(), t > inside ? t - inside : 0); nested = before + t;
    }
}
void owl_timing_frame(unsigned frame) { if (owl_timing) frames++; owl_timing = frame % 16 == 0; }
void owl_timing_report(char* text, size_t size) {
    unsigned all = 0, calls = 0; Kind top[512]; memcpy(top, kinds, sizeof top);
    for (auto& k : top) { all += k.us; calls += k.calls; }
    std::partial_sort(top, top + 10, top + 512, [](const Kind& a, const Kind& b) { return a.us > b.us; });
    unsigned f = frames ? frames : 1;
    int n = snprintf(text, size, "objects: %u.%02u ms, %u a frame |", all / f / 1000, all / f / 10 % 100, calls / f);
    for (int i = 0; i < 10 && top[i].us && n < (int)size - 80; i++) {
        char name[48]; int32_t j = 0; auto* s = top[i].type->name;
        for (; s && j < s->length && j < 47; j++) name[j] = (char)s->chars[j];
        name[j] = 0;
        n += snprintf(text + n, size - n, " %s %u.%02u (%u)", name, top[i].us / f / 1000, top[i].us / f / 10 % 100, top[i].calls / f);
    }
    memset(kinds, 0, sizeof kinds); frames = nested = 0;
}

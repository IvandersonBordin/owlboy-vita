// The two ends of the prepacked textures (rt/prepack.h): TexturePack.GetTexture asks for the bytes of a picture, and the GL bridge
// learns that the bytes it is given are a palette image that can go to the GPU as they are.
#include "rt/extra.h"
#include "rt/prepack.h"

namespace {
// The picture that was handed out last on this thread and what it is, until FNA3D uploads it.
struct Staged { const void* pixels; int32_t w, h, bits, size; };
thread_local Staged staged;
}  // namespace

// Called by the translated TexturePack.GetTexture (src/cs2cpp/BodyWriter.Intercept.cs). Returns the same array that
// LZ4Pickler.Unpickle would, or null when the original pack must be read: RGBA pixels, or a palette image for kinds 4 and 8.
extern "C" System::Array1<uint8_t>* PortPrepacked(int32_t start, int32_t width, int32_t height) {
    prepack::Entry e; const uint8_t* payload;
    staged.pixels = nullptr;
    if (!rt::PrepackGet(start, width, height, &e, &payload)) return nullptr;
    auto* r = System::Array1<uint8_t>::New(0);
    r->data = (uint8_t*)::rt::GcAlloc(e.raw, true);  // all of it is written below
    if (!r->data) r->data = (uint8_t*)::rt::AllocFailed(e.raw, true);
    r->length = (int32_t)e.raw;
    if (!prepack::Decode(payload - e.offset, e, r->data)) throw System::NewEx<System::InvalidDataException>(STR(u"Pack-vita.pak holds a damaged texture"));
    if (e.kind) staged = {r->data, width, height, (int32_t)e.kind, (int32_t)e.raw};
    return r;
}

// Called by OwlGL_UploadPalette with the pointer FNA3D got. True: `pixels` is a palette image of `*bits` bits and `*size` bytes.
extern "C" int OwlPrepack_Take(const void* pixels, int w, int h, int* bits, int* size) {
    if (!staged.pixels || staged.pixels != pixels || staged.w != w || staged.h != h) return 0;
    *bits = staged.bits; *size = staged.size; staged.pixels = nullptr;
    return 1;
}

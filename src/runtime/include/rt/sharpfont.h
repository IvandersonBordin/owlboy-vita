#pragma once
// The part of SharpFont that Owlboy uses, on top of FreeType (sharpfont.cpp).
#include "extra.h"
namespace SharpFont {
using ::System::Object; using ::System::String;
enum class KerningMode : int32_t { Default = 0, Unfitted = 1, Unscaled = 2 };
enum class LoadFlags : uint32_t { Default = 0, NoScale = 1, NoHinting = 2, Render = 4 };
enum class LoadTarget : int32_t { Normal = 0, Light = 65536, Mono = 131072 };
enum class RenderMode : int32_t { Normal = 0, Light = 1, Mono = 2, Lcd = 3, VerticalLcd = 4 };
struct Fixed16Dot16 { int32_t v = 0; Fixed16Dot16() = default; Fixed16Dot16(int32_t i) : v(i << 16) {} };
struct FT { static Fixed16Dot16 Sin(Fixed16Dot16 a) { return a; } };  // only called to see whether the library loads
struct Fixed26Dot6 {
    int32_t v = 0;
    static Fixed26Dot6 raw(long x) { Fixed26Dot6 r; r.v = (int32_t)x; return r; }
    static Fixed26Dot6 op_Implicit(int32_t i) { return raw(i * 64); }
    static Fixed26Dot6 op_Implicit(float f) { return raw((long)(f * 64)); }
    static float op_Explicit(Fixed26Dot6 a) { return a.ToSingle(); }
    static Fixed26Dot6 op_Subtraction(Fixed26Dot6 a, Fixed26Dot6 b) { return raw(a.v - b.v); }
    float ToSingle() { return v / 64.0f; }
};
struct FTVector26Dot6 { Fixed26Dot6 x, y; Fixed26Dot6 get_X() { return x; } Fixed26Dot6 get_Y() { return y; } };
struct Library : Object { void* lib = nullptr; void __init(); };
struct FTBitmap : Object { void* slot = nullptr; int32_t get_Width(); int32_t get_Rows(); ::System::Array1<uint8_t>* get_BufferData(); };
struct GlyphMetrics : Object { void* slot = nullptr; Fixed26Dot6 get_HorizontalBearingX(); Fixed26Dot6 get_HorizontalBearingY(); Fixed26Dot6 get_Width(); Fixed26Dot6 get_Height(); };
struct GlyphSlot : Object {
    void* slot = nullptr;
    FTVector26Dot6 get_Advance();
    GlyphMetrics* get_Metrics();
    FTBitmap* get_Bitmap();
    int32_t get_BitmapLeft();
    void RenderGlyph(RenderMode m);
};
struct Face : Object {
    void* face = nullptr;
    Library* lib = nullptr;
    void __init(Library* l, String* path);
    void SetCharSize(Fixed26Dot6 w, Fixed26Dot6 h, uint32_t hres, uint32_t vres);
    uint32_t GetCharIndex(uint32_t c);
    void LoadGlyph(uint32_t i, LoadFlags f, LoadTarget t);
    GlyphSlot* get_Glyph();
    bool get_HasKerning();
    FTVector26Dot6 GetKerning(uint32_t a, uint32_t b, KerningMode m);
};
}  // namespace SharpFont

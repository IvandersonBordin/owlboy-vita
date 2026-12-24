#include "rt/all.h"
#include "rt/sharpfont.h"
#include <ft2build.h>
#include FT_FREETYPE_H
namespace SharpFont {
using namespace ::System;
static void check(FT_Error e) { if (e) Throw(NewEx<Exception>(String::Concat(STR(u"FreeType error "), ToStr((int32_t)e)))); }
static FT_GlyphSlot S(void* p) { return (FT_GlyphSlot)p; }
static FT_Face F(void* p) { return (FT_Face)p; }
void Library::__init() { check(FT_Init_FreeType((FT_Library*)&lib)); }
int32_t FTBitmap::get_Width() { return S(slot)->bitmap.width; }
int32_t FTBitmap::get_Rows() { return S(slot)->bitmap.rows; }
Array1<uint8_t>* FTBitmap::get_BufferData() {
    auto& b = S(slot)->bitmap; int32_t n = b.rows * std::abs(b.pitch);
    auto* a = Array1<uint8_t>::New(n); std::memcpy(a->data, b.buffer, n); return a;
}
Fixed26Dot6 GlyphMetrics::get_HorizontalBearingX() { return Fixed26Dot6::raw(S(slot)->metrics.horiBearingX); }
Fixed26Dot6 GlyphMetrics::get_HorizontalBearingY() { return Fixed26Dot6::raw(S(slot)->metrics.horiBearingY); }
Fixed26Dot6 GlyphMetrics::get_Width() { return Fixed26Dot6::raw(S(slot)->metrics.width); }
Fixed26Dot6 GlyphMetrics::get_Height() { return Fixed26Dot6::raw(S(slot)->metrics.height); }
FTVector26Dot6 GlyphSlot::get_Advance() { return {Fixed26Dot6::raw(S(slot)->advance.x), Fixed26Dot6::raw(S(slot)->advance.y)}; }
GlyphMetrics* GlyphSlot::get_Metrics() { auto* m = New<GlyphMetrics>(); m->slot = slot; return m; }
FTBitmap* GlyphSlot::get_Bitmap() { auto* m = New<FTBitmap>(); m->slot = slot; return m; }
int32_t GlyphSlot::get_BitmapLeft() { return S(slot)->bitmap_left; }
void GlyphSlot::RenderGlyph(RenderMode m) { check(FT_Render_Glyph(S(slot), (FT_Render_Mode)m)); }
void Face::__init(Library* l, String* path) { lib = l; check(FT_New_Face((FT_Library)l->lib, path->ToUtf8(), 0, (FT_Face*)&face)); }
void Face::SetCharSize(Fixed26Dot6 w, Fixed26Dot6 h, uint32_t a, uint32_t b) { check(FT_Set_Char_Size(F(face), w.v, h.v, a, b)); }
uint32_t Face::GetCharIndex(uint32_t c) { return FT_Get_Char_Index(F(face), c); }
void Face::LoadGlyph(uint32_t i, LoadFlags f, LoadTarget t) { check(FT_Load_Glyph(F(face), i, (FT_Int32)f | (FT_Int32)t)); }
GlyphSlot* Face::get_Glyph() { auto* g = New<GlyphSlot>(); g->slot = F(face)->glyph; return g; }
bool Face::get_HasKerning() { return FT_HAS_KERNING(F(face)); }
FTVector26Dot6 Face::GetKerning(uint32_t a, uint32_t b, KerningMode m) { FT_Vector k{}; check(FT_Get_Kerning(F(face), a, b, (FT_UInt)m, &k)); return {Fixed26Dot6::raw(k.x), Fixed26Dot6::raw(k.y)}; }
}  // namespace SharpFont

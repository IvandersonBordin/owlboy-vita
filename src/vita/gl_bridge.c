// OpenGL for FNA3D on the PS Vita, on top of vitaGL.
// FNA3D takes its desktop OpenGL 2.1 path, with MojoShader writing GLSL ES 1.00 (the language vitaGL compiles). Functions vitaGL lacks and
// FNA3D insists on are provided here; the ones that cannot work say so once in the log instead of failing silently.
#include "gl_bridge.h"
#include <SDL.h>
#include <psp2/ctrl.h>
#include <psp2/gxm.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <string.h>
#include <vitaGL.h>
#include "palette.h"
#ifndef GL_MAX_DRAW_BUFFERS
#define GL_MAX_DRAW_BUFFERS 0x8824
#endif

extern void rt_log(const char *text);
extern void owl_frame(void);
extern void owl_before_swap(void);
int owl_gl_ram_mb = 24, owl_gl_cdram_mb = 0, owl_gl_phycont_mb = 0;  // 0: everything that is free
uint64_t owl_gl_swap_us;                                              // time spent waiting in the swap, read by the frame log

static int attributes[64], started, context;

static void once(int *flag, const char *what)
{
	char text[160];
	if (*flag) return;
	*flag = 1;
	SDL_snprintf(text, sizeof text, "gl: %s is not supported here", what);
	rt_log(text);
}
#define UNSUPPORTED(what) do { static int said; once(&said, what); } while (0)

static const GLubyte *getString(GLenum name)
{
	static char *extensions;
	if (name == GL_VERSION) return (const GLubyte *)"2.1 vitaGL";
	if (name == GL_EXTENSIONS) {
		if (!extensions) {
			const char *real = (const char *)glGetString(GL_EXTENSIONS);
			size_t n = strlen(real) + 64;
			extensions = SDL_malloc(n);
			SDL_snprintf(extensions, n, "%s GL_EXT_texture_compression_s3tc", real);
		}
		return (const GLubyte *)extensions;
	}
	return glGetString(name);
}
static void getIntegerv(GLenum name, GLint *out)
{
	*out = 0;  // vitaGL leaves the value alone for names it does not know, and FNA3D would use what was in memory
	if (name == GL_MAX_DRAW_BUFFERS) *out = 1;
	else if (name != 0x8D57 /* GL_MAX_SAMPLES: no multisampling */) glGetIntegerv(name, out);
}
static void blendColor(GLfloat r, GLfloat g, GLfloat b, GLfloat a) { if (r != 1 || g != 1 || b != 1 || a != 1) UNSUPPORTED("a blend factor"); }
static void drawBuffers(GLsizei n, const GLenum *b) { if (n > 1) UNSUPPORTED("drawing to several targets"); }
static void drawInstanced(GLenum m, GLsizei n, GLenum t, const GLvoid *i, GLsizei p, GLint b) { UNSUPPORTED("instanced drawing"); }
static void texImage3D(GLenum a, GLint b, GLint c, GLsizei d, GLsizei e, GLsizei f, GLint g, GLenum h, GLenum i, const GLvoid *j) { UNSUPPORTED("a 3D texture"); }
static void texSubImage3D(GLenum a, GLint b, GLint c, GLint d, GLint e, GLsizei f, GLsizei g, GLsizei h, GLenum i, GLenum j, const GLvoid *k) { UNSUPPORTED("a 3D texture"); }

// FNA3D creates a compressed texture empty and fills it afterwards; vitaGL only takes a whole level at once.
static void compressedTexSubImage2D(GLenum target, GLint level, GLint x, GLint y, GLsizei w, GLsizei h, GLenum format, GLsizei size, const GLvoid *data)
{
	if (x || y) UNSUPPORTED("filling part of a compressed texture");
	else glCompressedTexImage2D(target, level, format, w, h, 0, size, data);
}
static void compressedTexImage2D(GLenum target, GLint level, GLenum format, GLsizei w, GLsizei h, GLint border, GLsizei size, const GLvoid *data)
{
	if (data) glCompressedTexImage2D(target, level, format, w, h, border, size, data);
}
static void getBufferSubData(GLenum target, GLintptr offset, GLsizeiptr size, GLvoid *out)
{
	const char *p = glMapBufferRange(target, offset, size, GL_MAP_READ_BIT);
	if (p) memcpy(out, p, size); else memset(out, 0, size);
	glUnmapBuffer(target);
}
// Copies the first level of the bound texture, line by line because the GPU pads the lines. Palettes are expanded again.
static void getTexImage(GLenum target, GLint level, GLenum format, GLenum type, GLvoid *out)
{
	SceGxmTexture *t = vglGetGxmTexture(target);
	const uint8_t *p = vglGetTexDataPointer(target);
	if (!t || !p || level || format != GL_RGBA || type != GL_UNSIGNED_BYTE) { UNSUPPORTED("reading this kind of texture"); return; }
	unsigned w = sceGxmTextureGetWidth(t), h = sceGxmTextureGetHeight(t), kind = sceGxmTextureGetType(t), wide = (w + 7) & ~7u;
	unsigned base = sceGxmTextureGetFormat(t) & 0x9F000000  /* without the colour order */;
	glFinish();
	if (base == SCE_GXM_TEXTURE_BASE_FORMAT_P8 || base == SCE_GXM_TEXTURE_BASE_FORMAT_P4) {
		const uint32_t *colour = sceGxmTextureGetPalette(t);
		int p4 = base == SCE_GXM_TEXTURE_BASE_FORMAT_P4;
		for (unsigned y = 0; y < h; y++, p += p4 ? wide / 2 : wide)
			for (unsigned x = 0; x < w; x++)
				((uint32_t *)out)[y * w + x] = colour[p4 ? (x & 1 ? p[x / 2] >> 4 : p[x / 2] & 15) : p[x]];
		return;
	}
	unsigned stride = kind == SCE_GXM_TEXTURE_LINEAR_STRIDED ? sceGxmTextureGetStride(t) : wide * 4;
	for (unsigned y = 0; y < h; y++) memcpy((char *)out + y * w * 4, p + y * stride, w * 4);
}

// Called by FNA3D (tools/patch_fna3d.py) with a whole image for the bound texture. The game is pixel art: nearly every picture has few
// colours and fits in 4 or 8 bits per pixel without any loss. Returns 0 when it does not, and FNA3D uploads it as usual.
int OwlPrepack_Take(const void *pixels, int w, int h, int *bits, int *size);  // src/runtime/src/prepack_glue.cpp
int OwlGL_UploadPalette(int w, int h, const void *pixels)
{
	int bits, size;
	if (OwlPrepack_Take(pixels, w, h, &bits, &size)) {  // already a palette, made on the PC
		glCompressedTexImage2D(GL_TEXTURE_2D, 0, bits == 4 ? GL_PALETTE4_RGBA8_OES : GL_PALETTE8_RGBA8_OES, w, h, 0, size, pixels);
		return 1;
	}
	uint8_t *packed = PaletteEncode(pixels, w, h, &bits, &size);
	if (!packed) return 0;
	glCompressedTexImage2D(GL_TEXTURE_2D, 0, bits == 4 ? GL_PALETTE4_RGBA8_OES : GL_PALETTE8_RGBA8_OES, w, h, 0, size, packed);
	free(packed);
	return 1;
}
// Turns the bound palette texture back into a plain one, because the game is about to change a part of it.
void OwlGL_ExpandPalette(int w, int h)
{
	void *pixels = malloc(w * h * 4);
	if (!pixels) { rt_log("gl: no memory to expand a palette texture"); return; }
	getTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
	free(pixels);
}

// vitaGL only has depth renderbuffers. FNA3D draws the game's picture into a colour one before scaling it to the screen, so a texture stands in.
static struct { GLuint buffer, texture; } colours[16];
static GLuint bound;
static GLuint *colourOf(GLuint buffer)
{
	for (int i = 0; i < 16; i++) if (buffer && colours[i].buffer == buffer) return &colours[i].texture;
	return NULL;
}
static void bindRenderbuffer(GLenum target, GLuint buffer) { bound = buffer; glBindRenderbuffer(target, buffer); }
static void renderbufferStorage(GLenum target, GLenum format, GLsizei w, GLsizei h)
{
	GLint before;
	GLuint *texture = colourOf(bound);
	if (format != GL_RGBA8 && format != GL_RGBA) { glRenderbufferStorage(target, format, w, h); return; }
	glGetIntegerv(GL_TEXTURE_BINDING_2D, &before);
	for (int i = 0; i < 16 && !texture; i++) if (!colours[i].buffer) {
		colours[i].buffer = bound; texture = &colours[i].texture;
		glGenTextures(1, texture);
	}
	if (!texture) { rt_log("gl: too many colour renderbuffers"); return; }
	glBindTexture(GL_TEXTURE_2D, *texture);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
	glBindTexture(GL_TEXTURE_2D, before);
}
static void framebufferRenderbuffer(GLenum target, GLenum where, GLenum kind, GLuint buffer)
{
	GLuint *texture = colourOf(buffer);
	if (texture) glFramebufferTexture2D(target, where, GL_TEXTURE_2D, *texture, 0);
	else if (where != GL_COLOR_ATTACHMENT0) glFramebufferRenderbuffer(target, where, kind, buffer);
}
static void deleteRenderbuffers(GLsizei n, const GLuint *buffers)
{
	for (int i = 0; i < n; i++) for (int j = 0; j < 16; j++) if (buffers[i] && colours[j].buffer == buffers[i]) {
		glDeleteTextures(1, &colours[j].texture);
		colours[j].buffer = 0;
	}
	glDeleteRenderbuffers(n, buffers);
}

void OwlGL_Finish(void) { glFinish(); }  // called by FNA3D (tools/patch_fna3d.py) before it reads a picture back

// vitaGL frees video memory from its clean-up thread while the game's thread allocates, and these heaps have no lock of their own that we know of.
static SceKernelLwMutexWork heapLock;
static void lockHeaps(void)
{
	static int ready;  // the first call comes from vglInit, before the clean-up thread exists
	if (!ready) { sceKernelCreateLwMutex(&heapLock, "owl_gl_heaps", 0, 0, NULL); ready = 1; }
	sceKernelLockLwMutex(&heapLock, 1, NULL);
}
#define LOCKED(type, call) do { lockHeaps(); type r = call; sceKernelUnlockLwMutex(&heapLock, 1); return r; } while (0)
void *__real_sceClibMspaceMalloc(SceClibMspace s, SceSize n);
void *__wrap_sceClibMspaceMalloc(SceClibMspace s, SceSize n) { LOCKED(void *, __real_sceClibMspaceMalloc(s, n)); }
void *__real_sceClibMspaceMemalign(SceClibMspace s, SceSize a, SceSize n);
void *__wrap_sceClibMspaceMemalign(SceClibMspace s, SceSize a, SceSize n) { LOCKED(void *, __real_sceClibMspaceMemalign(s, a, n)); }
void *__real_sceClibMspaceRealloc(SceClibMspace s, void *p, SceSize n);
void *__wrap_sceClibMspaceRealloc(SceClibMspace s, void *p, SceSize n) { LOCKED(void *, __real_sceClibMspaceRealloc(s, p, n)); }
void *__real_sceClibMspaceCalloc(SceClibMspace s, SceSize k, SceSize n);
void *__wrap_sceClibMspaceCalloc(SceClibMspace s, SceSize k, SceSize n) { LOCKED(void *, __real_sceClibMspaceCalloc(s, k, n)); }
void __real_sceClibMspaceFree(SceClibMspace s, void *p);
void __wrap_sceClibMspaceFree(SceClibMspace s, void *p) { lockHeaps(); __real_sceClibMspaceFree(s, p); sceKernelUnlockLwMutex(&heapLock, 1); }
void __real_sceClibMspaceMallocStats(SceClibMspace s, SceClibMspaceStats *out);
void __wrap_sceClibMspaceMallocStats(SceClibMspace s, SceClibMspaceStats *out) { lockHeaps(); __real_sceClibMspaceMallocStats(s, out); sceKernelUnlockLwMutex(&heapLock, 1); }

static const struct { const char *name; void *fn; } own[] = {
	{ "glGetIntegerv", getIntegerv }, { "glBindRenderbuffer", bindRenderbuffer }, { "glRenderbufferStorage", renderbufferStorage },
	{ "glFramebufferRenderbuffer", framebufferRenderbuffer }, { "glDeleteRenderbuffers", deleteRenderbuffers },
	{ "glGetString", getString }, { "glBlendColor", blendColor }, { "glDrawBuffers", drawBuffers },
	{ "glDrawElementsInstancedBaseVertex", drawInstanced }, { "glTexImage3D", texImage3D }, { "glTexSubImage3D", texSubImage3D },
	{ "glCompressedTexSubImage2D", compressedTexSubImage2D }, { "glCompressedTexImage2D", compressedTexImage2D },
	{ "glGetBufferSubData", getBufferSubData }, { "glGetTexImage", getTexImage },
	{ "glDrawRangeElementsBaseVertex", glDrawRangeElementsBaseVertex },
};

int SDL_GL_LoadLibrary(const char *path) { return 0; }
int SDL_GL_SetAttribute(SDL_GLattr a, int v) { if ((unsigned)a < 64) attributes[a] = v; return 0; }
int SDL_GL_GetAttribute(SDL_GLattr a, int *v)
{
	*v = a == SDL_GL_CONTEXT_PROFILE_MASK ? SDL_GL_CONTEXT_PROFILE_COMPATIBILITY
	   : a == SDL_GL_CONTEXT_FLAGS || a == SDL_GL_MULTISAMPLESAMPLES ? 0 : (unsigned)a < 64 ? attributes[a] : 0;
	return 0;
}
SDL_GLContext SDL_GL_CreateContext(SDL_Window *window)
{
	const int mb = 1024 * 1024;
	SceKernelFreeMemorySizeInfo f = { .size = sizeof f };
	if (started) return &context;
	sceKernelGetFreeMemorySize(&f);
#ifndef OWL_RELEASE
	char text[200];
	SDL_snprintf(text, sizeof text, "gl: free before start: main %d MB, video %d MB, contiguous %d MB", f.size_user / mb, f.size_cdram / mb, f.size_phycont / mb);
	rt_log(text);
#endif
	int cdram = owl_gl_cdram_mb ? owl_gl_cdram_mb * mb : (f.size_cdram - SCE_GXM_DEFAULT_PARAMETER_BUFFER_SIZE) & ~(256 * 1024 - 1);
	int phycont = owl_gl_phycont_mb ? owl_gl_phycont_mb * mb : f.size_phycont & ~(mb - 1);
	vglSetCircularPoolSize(16 * mb);  // vertices and uniforms of the frames in flight; the default took all 32 MB of the main pool
	vglSetupRenderTargetScenesNum(1, 4);  // a target is drawn into several times a frame: with 1 the second scene would wait for the first
	vglSetupGarbageCollector(0x10000100, SCE_KERNEL_CPU_MASK_USER_2);
	vglInitWithCustomSizes(0, 960, 544, owl_gl_ram_mb * mb, cdram, phycont, 0, SCE_GXM_MULTISAMPLE_NONE);
#ifndef OWL_RELEASE
	SDL_snprintf(text, sizeof text, "gl: pools: main %u MB, video %u MB, contiguous %u MB", (unsigned)vglMemTotal(VGL_MEM_RAM) / mb,
	             (unsigned)vglMemTotal(VGL_MEM_VRAM) / mb, (unsigned)vglMemTotal(VGL_MEM_PHYCONT) / mb);
	rt_log(text);
#endif
	SDL_SetHint("FNA3D_MOJOSHADER_PROFILE", "glsles");
	started = 1;
	return &context;
}
void SDL_GL_DeleteContext(SDL_GLContext c) {}  // vitaGL lives until the program ends
void *SDL_GL_GetProcAddress(const char *name)
{
	for (unsigned i = 0; i < SDL_arraysize(own); i++) if (!strcmp(name, own[i].name)) return own[i].fn;
	return vglGetProcAddress(name);
}
#ifndef OWL_RELEASE   // development builds only: the frame counter and the pool peak (OWL_RELEASE leaves them out)
// The frame counter on screen: two digits in the top left corner, drawn as lit segments (scissored clears, so no shader and no texture).
// L + R + SELECT together turns it on or off; ux0:data/owlboy/fps.txt keeps it on across starts. Green at 58 fps or more, yellow from
// 45, red below. The state FNA3D left (framebuffer, scissor, clear colour, colour mask) is put back afterwards.
#define FPS_FLAG "ux0:data/owlboy/fps.txt"
static int fpsOn = -1, fpsShown, fpsFrames, fpsCombo;
static uint64_t fpsSince;
static void fpsRect(int x, int y, int w, int h) { glScissor(x, 544 - y - h, w, h); glClear(GL_COLOR_BUFFER_BIT); }
static void fpsDigit(int x, int y, int d)
{
	static const unsigned char lit[10] = { 0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F };  // bits: top, top right, bottom right, bottom, bottom left, top left, middle
	const int w = 14, h = 24, t = 3, m = h / 2 - t / 2, s = lit[d];
	if (s & 0x01) fpsRect(x, y, w, t);
	if (s & 0x02) fpsRect(x + w - t, y, t, h / 2);
	if (s & 0x04) fpsRect(x + w - t, y + h / 2, t, h - h / 2);
	if (s & 0x08) fpsRect(x, y + h - t, w, t);
	if (s & 0x10) fpsRect(x, y + h / 2, t, h - h / 2);
	if (s & 0x20) fpsRect(x, y, t, h / 2);
	if (s & 0x40) fpsRect(x, y + m, w, t);
}
static void fpsOverlay(void)
{
	SceCtrlData pad;
	if (fpsOn < 0) { SceIoStat st; fpsOn = sceIoGetstat(FPS_FLAG, &st) >= 0; fpsSince = sceKernelGetProcessTimeWide(); }
	const unsigned combo = SCE_CTRL_LTRIGGER | SCE_CTRL_RTRIGGER | SCE_CTRL_SELECT;
	int held = sceCtrlPeekBufferPositive(0, &pad, 1) > 0 && (pad.buttons & combo) == combo;
	if (held && !fpsCombo) {
		fpsOn = !fpsOn;
		if (fpsOn) { SceUID f = sceIoOpen(FPS_FLAG, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666); if (f >= 0) sceIoClose(f); }
		else sceIoRemove(FPS_FLAG);
		rt_log(fpsOn ? "fps counter on" : "fps counter off");
	}
	fpsCombo = held;
	uint64_t now = sceKernelGetProcessTimeWide();
	fpsFrames++;
	if (now - fpsSince >= 500000) { fpsShown = (int)((fpsFrames * 1000000ull + (now - fpsSince) / 2) / (now - fpsSince)); fpsFrames = 0; fpsSince = now; }
	if (!fpsOn) return;
	GLint fb, box[4]; GLfloat clear[4]; GLboolean mask[4], scissor = glIsEnabled(GL_SCISSOR_TEST);
	glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fb); glGetIntegerv(GL_SCISSOR_BOX, box); glGetFloatv(GL_COLOR_CLEAR_VALUE, clear); glGetBooleanv(GL_COLOR_WRITEMASK, mask);
	if (fb) glBindFramebuffer(GL_FRAMEBUFFER, 0);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	if (!scissor) glEnable(GL_SCISSOR_TEST);
	int v = fpsShown > 99 ? 99 : fpsShown;
	glClearColor(0, 0, 0, 1); fpsRect(6, 6, 46, 36);
	if (v >= 58) glClearColor(0.3f, 1, 0.3f, 1); else if (v >= 45) glClearColor(1, 0.85f, 0.2f, 1); else glClearColor(1, 0.3f, 0.3f, 1);
	if (v >= 10) fpsDigit(12, 12, v / 10);
	fpsDigit(32, 12, v % 10);
	glClearColor(clear[0], clear[1], clear[2], clear[3]);
	glScissor(box[0], box[1], box[2], box[3]);
	if (!scissor) glDisable(GL_SCISSOR_TEST);
	glColorMask(mask[0], mask[1], mask[2], mask[3]);
	if (fb) glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)fb);
}

// How much of this frame's third of the circular pool (vertices and uniforms) was used: logged when the peak grows by a quarter megabyte.
// Past its third, vitaGL allocates outside the pool, which is slower. vgl.c keeps these arrays global.
extern uint8_t *circular_data_pool[], *circular_data_pool_ptr[];
extern int vgl_circular_idx;
static void circularPeak(void)
{
	static uint32_t peak, logged;
	uint32_t used = (uint32_t)(circular_data_pool_ptr[vgl_circular_idx] - circular_data_pool[vgl_circular_idx]);
	if (used <= peak) return;
	peak = used;
	if (peak < logged + 256 * 1024) return;
	logged = peak;
	char text[100];
	SDL_snprintf(text, sizeof text, "gl: circular pool peak %u KB of %u KB a frame", (unsigned)(peak / 1024), (unsigned)(16 * 1024 / 3));
	rt_log(text);
}
#endif

void SDL_GL_SwapWindow(SDL_Window *window)
{
	owl_before_swap();
#ifndef OWL_RELEASE
	circularPeak();
	fpsOverlay();
#endif
	uint64_t t = SDL_GetPerformanceCounter();
	vglSwapBuffers(GL_FALSE);
	owl_gl_swap_us += (SDL_GetPerformanceCounter() - t) * 1000000 / SDL_GetPerformanceFrequency();
	owl_frame();
}
int SDL_GL_SetSwapInterval(int n) { vglWaitVblankStart(n ? GL_TRUE : GL_FALSE); return 0; }

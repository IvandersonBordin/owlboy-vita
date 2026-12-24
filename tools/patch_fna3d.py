#!/usr/bin/env python3
"""Our PS Vita edits to a copy of FNA3D's sources. Usage: patch_fna3d.py <source dir> [sharp]. Each anchor must occur exactly once.
With "sharp" only SHARP is applied (the PC preview build); without it EDITS and SHARP both are."""
import sys
GL = 'src/FNA3D_Driver_OpenGL.c'
EDITS = [
    (GL, '\t*flags = SDL_WINDOW_OPENGL;', '\t*flags = 0; /* Vita: vitaGL owns the display, SDL only makes a plain window */'),
    # Plain textures get their memory at the first upload, as a palette when the picture allows it (src/vita/gl_bridge.c).
    (GL, 'struct OpenGLTexture /* Cast from FNA3D_Texture* */\n{\n', 'int OwlGL_UploadPalette(int w, int h, const void *pixels);\nvoid OwlGL_ExpandPalette(int w, int h);\n'
         'struct OpenGLTexture /* Cast from FNA3D_Texture* */\n{\n'),
    (GL, '\tOpenGLTexture *next; /* linked list */\n\tuint8_t external;\n', '\tOpenGLTexture *next; /* linked list */\n\tuint8_t external;\n\tuint8_t owlState; /* Vita: 0 plain, 1 no memory yet, 2 palette */\n'),
    (GL, '\tresult->twod.width = width;\n\tresult->twod.height = height;\n\n\tglFormat = XNAToGL_TextureFormat[format];\n',
         '\tresult->twod.width = width;\n\tresult->twod.height = height;\n\tresult->owlState = !isRenderTarget && levelCount == 1 && format == FNA3D_SURFACEFORMAT_COLOR;\n'
         '\tif (result->owlState)\n\t{\n\t\treturn (FNA3D_Texture*) result;\n\t}\n\n\tglFormat = XNAToGL_TextureFormat[format];\n'),
    (GL, '\t\t/* Set pixel alignment to match texel size in bytes. */\n\t\tpackSize = OPENGL_INTERNAL_Texture_GetPixelStoreAlignment(glTexture->format);\n\t\tif (packSize != 4)\n\t\t{\n\t\t\trenderer->glPixelStorei(\n\t\t\t\tGL_UNPACK_ALIGNMENT,\n\t\t\t\tpackSize\n\t\t\t);\n\t\t}\n\n\t\trenderer->glTexSubImage2D(\n\t\t\tGL_TEXTURE_2D,\n\t\t\tlevel,\n\t\t\tx,\n\t\t\ty,\n\t\t\tw,\n\t\t\th,\n',
         '\t\tif (glTexture->owlState)\n\t\t{\n\t\t\tuint8_t whole = x == 0 && y == 0 && w == glTexture->twod.width && h == glTexture->twod.height;\n\t\t\tif (whole && OwlGL_UploadPalette(w, h, data))\n\t\t\t{\n\t\t\t\tglTexture->owlState = 2;\n\t\t\t\treturn;\n\t\t\t}\n'
         '\t\t\tif (!whole && glTexture->owlState == 2)\n\t\t\t{\n\t\t\t\tOwlGL_ExpandPalette(glTexture->twod.width, glTexture->twod.height);\n\t\t\t}\n\t\t\telse\n\t\t\t{\n\t\t\t\trenderer->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, glTexture->twod.width, glTexture->twod.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);\n\t\t\t}\n\t\t\tglTexture->owlState = 0;\n\t\t}\n\n'
         '\t\t/* Set pixel alignment to match texel size in bytes. */\n\t\tpackSize = OPENGL_INTERNAL_Texture_GetPixelStoreAlignment(glTexture->format);\n\t\tif (packSize != 4)\n\t\t{\n\t\t\trenderer->glPixelStorei(\n\t\t\t\tGL_UNPACK_ALIGNMENT,\n\t\t\t\tpackSize\n\t\t\t);\n\t\t}\n\n\t\trenderer->glTexSubImage2D(\n\t\t\tGL_TEXTURE_2D,\n\t\t\tlevel,\n\t\t\tx,\n\t\t\ty,\n\t\t\tw,\n\t\t\th,\n'),
    # One framebuffer per render target, kept between frames. FNA3D has a single one and swaps its attachments; on vitaGL every swap between
    # two sizes throws the GXM render target and a 4 MB depth buffer away and makes new ones, several times a frame (Owlboy's darkness).
    (GL, '\nstatic void OPENGL_SetRenderTargets(\n\tFNA3D_Renderer *driverData,\n', """
void OwlGL_Finish(void); /* waits for the pictures already sent to the GPU */
static struct { GLuint fbo, texture, depth; uint32_t used; } owlTargets[8];
static uint32_t owlTargetClock;

static void OwlDropTarget(OpenGLRenderer *renderer, int32_t i)
{
	if (renderer->currentDrawFramebuffer == owlTargets[i].fbo || renderer->currentReadFramebuffer == owlTargets[i].fbo)
	{
		BindFramebuffer(renderer, renderer->targetFramebuffer);
	}
	renderer->glDeleteFramebuffers(1, &owlTargets[i].fbo);
	owlTargets[i].fbo = 0;
}
static GLuint OwlTargetOf(GLuint texture)
{
	int32_t i;
	for (i = 0; i < 8; i += 1) if (owlTargets[i].fbo && owlTargets[i].texture == texture) return owlTargets[i].fbo;
	return 0;
}
static void OwlForget(OpenGLRenderer *renderer, GLuint texture, GLuint depth)
{
	int32_t i;
	for (i = 0; i < 8; i += 1)
	{
		if (owlTargets[i].fbo && ((texture && owlTargets[i].texture == texture) || (depth && owlTargets[i].depth == depth))) OwlDropTarget(renderer, i);
	}
}
static void OwlBindTarget(OpenGLRenderer *renderer, GLuint texture, GLuint depth, FNA3D_DepthFormat format)
{
	int32_t i, at = -1;
	for (i = 0; i < 8; i += 1)
	{
		if (owlTargets[i].fbo && owlTargets[i].texture == texture && owlTargets[i].depth == depth)
		{
			owlTargets[i].used = ++owlTargetClock;
			BindFramebuffer(renderer, owlTargets[i].fbo);
			return;
		}
	}
	OwlForget(renderer, texture, 0); /* the same picture with another depth buffer */
	for (i = 0; i < 8; i += 1)
	{
		if (!owlTargets[i].fbo) { at = i; break; }
		if (at < 0 || owlTargets[i].used < owlTargets[at].used) at = i;
	}
	if (owlTargets[at].fbo) OwlDropTarget(renderer, at);
	renderer->glGenFramebuffers(1, &owlTargets[at].fbo);
	owlTargets[at].texture = texture; owlTargets[at].depth = depth; owlTargets[at].used = ++owlTargetClock;
	BindFramebuffer(renderer, owlTargets[at].fbo);
	renderer->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
	if (depth)
	{
		renderer->glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
		if (format == FNA3D_DEPTHFORMAT_D24S8) renderer->glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_RENDERBUFFER, depth);
	}
}

static void OPENGL_SetRenderTargets(
	FNA3D_Renderer *driverData,
"""),
    (GL, '\telse\n\t{\n\t\tBindFramebuffer(renderer, renderer->targetFramebuffer);\n\t\trenderer->renderTargetBound = 1;\n\t}\n', """	else if (numRenderTargets == 1 && renderTargets[0].colorBuffer == NULL && renderTargets[0].type == FNA3D_RENDERTARGET_TYPE_2D)
	{
		OwlBindTarget(renderer, ((OpenGLTexture*) renderTargets[0].texture)->handle, rb ? rb->handle : 0, depthFormat);
		renderer->renderTargetBound = 1;
		renderer->currentDepthStencilFormat = depthFormat;
		ApplySRGBFlag(renderer, ((OpenGLTexture*) renderTargets[0].texture)->format == FNA3D_SURFACEFORMAT_COLORSRGB_EXT);
		return;
	}
	else
	{
		BindFramebuffer(renderer, renderer->targetFramebuffer);
		renderer->renderTargetBound = 1;
	}
"""),
    (GL, '\tuint8_t texUnbound = (\trenderer->currentDrawBuffers != 1 ||\n\t\t\t\trenderer->currentAttachments[0] != texture->handle\t);\n',
         '\tGLuint owlTarget = OwlTargetOf(texture->handle);\n\tuint8_t texUnbound = !owlTarget && (\trenderer->currentDrawBuffers != 1 ||\n\t\t\t\trenderer->currentAttachments[0] != texture->handle\t);\n'
         '\tif (owlTarget)\n\t{\n\t\tOwlGL_Finish();\n\t}\n'),
    (GL, '\t\tBindReadFramebuffer(renderer, renderer->targetFramebuffer);\n', '\t\tBindReadFramebuffer(renderer, owlTarget ? owlTarget : renderer->targetFramebuffer);\n'),
    (GL, '\tOpenGLTexture *texture\n) {\n\tint32_t i;\n\tfor (i = 0; i < renderer->numAttachments; i += 1)\n', '\tOpenGLTexture *texture\n) {\n\tint32_t i;\n\tOwlForget(renderer, texture->handle, 0);\n\tfor (i = 0; i < renderer->numAttachments; i += 1)\n'),
    (GL, '\t/* Check color attachments */\n\tint32_t i;\n', '\t/* Check color attachments */\n\tint32_t i;\n\tOwlForget(renderer, 0, renderbuffer->handle);\n'),
]

# Sharp bilinear sampling for SpriteBatch's pixel shader (SpriteEffect), on the Vita and the PC. The game draws with point sampling; at 1.5x some art
# texels become one screen pixel and some two, so lines look uneven. The rewritten shader moves the sample so that the inside of a texel stays flat and
# only a one-pixel band at its edge blends with the neighbour. The shader is recognised by its body (only SpriteEffect's pixel shader has it), takes the
# texture size from a uniform set before each draw, and the texture is switched to linear filtering only while that shader is bound and the back buffer
# is 960x544. The art is not premultiplied and its transparent texels are black, so a plain linear blend at a sprite edge would draw a dark
# fringe: the colour is divided by the blended alpha and multiplied by the alpha of the nearest texel (one more fetch, only on edge pixels).
# Scale about 1 (the 1:1 final copy) is sampled as points; scale below 1 (text, drawn from a 2x font texture) as plain bilinear, like the old 2x-then-shrink
# pipeline; above 1 as sharp bilinear. Names s and t are avoided in the GLSL: vitaGL's translator defines them as x and y.
MS = 'MojoShader/mojoshader_opengl.c'
SHARP = [
    (MS, '    int uses_pointsize;\n', '    int uses_pointsize;\n    int owl_sprite; /* the program holds the sharp-bilinear SpriteEffect pixel shader */\n    GLint owl_size_loc;\n    float owl_w, owl_h;\n'),
    (MS, '    program->ps_vpos_flip_loc = glsl_uniform_loc(program, "vposFlip");\n',
         '    program->ps_vpos_flip_loc = glsl_uniform_loc(program, "vposFlip");\n    program->owl_size_loc = glsl_uniform_loc(program, "owlSize");\n    program->owl_sprite = program->owl_size_loc != -1;\n'),
    (MS, 'static int impl_GLSL_CompileShader(const MOJOSHADER_parseData *pd, GLuint *s)\n{\n', r"""/* Returns a rewritten copy of SpriteEffect's pixel shader, or NULL for every other shader. */
static char *owl_sharpen(const MOJOSHADER_parseData *pd, GLint *newlen)
{
    static const char body[] = "\tps_r0 = texture2D(ps_s0, ps_t0.xy);\n\tps_r0 = ps_r0 * ps_v0;\n\tps_oC0 = ps_r0;\n";
    static const char lead[] = "\tps_r0 = ";
    static const char call[] = "texture2D(ps_s0, ps_t0.xy)";
    static const char sharp[] = "owlSample(ps_t0.xy)";
    static const char ext[] = "#extension GL_OES_standard_derivatives : enable\n";
    static const char helper[] =
        "uniform vec2 owlSize;\n"
        "vec4 owlSample(vec2 uv)\n{\n"
        "\tif (owlSize.x <= 0.0) return texture2D(ps_s0, uv);\n"
        "\tvec2 texel = uv * owlSize;\n"
        "\tvec2 d = max(abs(dFdx(texel)) + abs(dFdy(texel)), vec2(0.0001, 0.0001));\n"
        "\tvec2 sc = 1.0 / d;\n"
        "\tsc = mix(max(sc, vec2(1.0, 1.0)), vec2(1000.0, 1000.0), step(abs(sc - 1.0), vec2(0.02, 0.02)));\n"
        "\tvec2 base = floor(texel);\n"
        "\tvec2 sub = fract(texel) - 0.5;\n"
        "\tvec2 rng = 0.5 - 0.5 / sc;\n"
        "\tvec2 f = (sub - clamp(sub, -rng, rng)) * sc + 0.5;\n"
        "\tvec4 c = texture2D(ps_s0, (base + f) / owlSize);\n"
        "\tif (c.w > 0.001 && c.w < 0.999)\n\t{\n"
        "\t\tfloat ap = texture2D(ps_s0, (base + 0.5) / owlSize).w;\n"
        "\t\tc.xyz = min(c.xyz / c.w * (ap > 0.001 ? ap : 1.0), vec3(1.0, 1.0, 1.0));\n"
        "\t}\n"
        "\treturn c;\n}\n\n";
    const char *src = pd->output;
    const char *main_at, *body_at, *call_at;
    char *out, *w;
    size_t vline = 0, total;
    int es = strncmp(src, "#version 100", 12) == 0;

    if (pd->shader_type != MOJOSHADER_TYPE_PIXEL || strstr(src, "ps_uniforms") != NULL || strstr(src, "ps_c0") != NULL)
        return NULL;
    main_at = strstr(src, "void main()");
    body_at = strstr(src, body);
    if (main_at == NULL || body_at == NULL || body_at < main_at || strstr(body_at + 1, body) != NULL)
        return NULL;
    if (es)
    {
        while (src[vline] != '\n') vline++;
        vline++;
    } // if
    total = strlen(src) + sizeof (helper) + sizeof (ext) + sizeof (sharp) + 1;
    out = (char *) Malloc(total);
    if (out == NULL)
        return NULL;
    w = out;
    call_at = body_at + strlen(lead);
    memcpy(w, src, vline); w += vline;
    if (es) { memcpy(w, ext, sizeof (ext) - 1); w += sizeof (ext) - 1; }
    memcpy(w, src + vline, main_at - (src + vline)); w += main_at - (src + vline);
    memcpy(w, helper, sizeof (helper) - 1); w += sizeof (helper) - 1;
    memcpy(w, main_at, call_at - main_at); w += call_at - main_at;
    memcpy(w, sharp, sizeof (sharp) - 1); w += sizeof (sharp) - 1;
    memcpy(w, call_at + strlen(call), strlen(call_at + strlen(call)) + 1);
    *newlen = (GLint) strlen(out);
    return out;
} // owl_sharpen

static int impl_GLSL_CompileShader(const MOJOSHADER_parseData *pd, GLuint *s)
{
"""),
    (MS, '        ctx->glShaderSource(shader, 1, (const GLchar**) &pd->output, &codelen);\n',
         '        GLint newlen = codelen;\n        char *rewritten = owl_sharpen(pd, &newlen);\n        const GLchar *text = rewritten ? rewritten : pd->output;\n        ctx->glShaderSource(shader, 1, &text, &newlen);\n        Free(rewritten);\n'),
    (MS, 'void MOJOSHADER_glDeleteProgram(MOJOSHADER_glProgram *program)\n{\n', r"""int MOJOSHADER_glProgramIsSprite(void)
{
    return ctx->bound_program != NULL && ctx->bound_program->owl_sprite;
} // MOJOSHADER_glProgramIsSprite

void MOJOSHADER_glProgramSpriteSize(float w, float h)
{
    MOJOSHADER_glProgram *program = ctx->bound_program;
    if (program != NULL && program->owl_sprite && (program->owl_w != w || program->owl_h != h))
    {
        ctx->glUniform2f(program->owl_size_loc, w, h);
        program->owl_w = w;
        program->owl_h = h;
    } // if
} // MOJOSHADER_glProgramSpriteSize

void MOJOSHADER_glDeleteProgram(MOJOSHADER_glProgram *program)
{
"""),
    ('MojoShader/mojoshader.h', '                                               int renderTargetBound);\n',
         '                                               int renderTargetBound);\n\n/* Sharp-bilinear SpriteEffect pixel shader (our edit): is it the bound program, and tell it the size of texture 0 (0, 0 = plain sampling). */\nDECLSPEC int MOJOSHADER_glProgramIsSprite(void);\nDECLSPEC void MOJOSHADER_glProgramSpriteSize(float w, float h);\n'),
    (GL, 'static void OPENGL_VerifySampler(\n', r"""/* Sharp bilinear: the sampler the game asked for on unit 0 and the texture it was for. owlSharpOn: the texture is shown as linear
 * because the sprite shader is bound. */
static FNA3D_SamplerState owlAsked, owlLinear;
static OpenGLTexture *owlTex0;
static uint8_t owlSharpOn;

static void OPENGL_VerifySampler(
"""),
    (GL, '\tif (\ttex == renderer->textures[index] &&\n', r"""	if (index == 0)
	{
		owlAsked = *sampler;
		owlTex0 = tex;
		if (owlSharpOn && sampler->filter == FNA3D_TEXTUREFILTER_POINT)
		{
			owlLinear = *sampler;
			owlLinear.filter = FNA3D_TEXTUREFILTER_LINEAR;
			sampler = &owlLinear;
		}
	}
	if (	tex == renderer->textures[index] &&
"""),
    (GL, 'static void OPENGL_ApplyVertexBufferBindings(\n', r"""/* Before every draw: the sprite shader gets the size of texture 0 and linear filtering (only for a 960x544 screen); anything else is as the game asked. */
static void OwlSharpForDraw(OpenGLRenderer *renderer)
{
	uint8_t want = 0;
	OpenGLTexture *tex = renderer->textures[0];
	if (MOJOSHADER_glProgramIsSprite() && renderer->backbuffer->width == 960 && renderer->backbuffer->height == 544 &&
		tex != &NullTexture && tex == owlTex0 && tex->target == GL_TEXTURE_2D && tex->twod.width > 0 && tex->twod.height > 0 &&
		owlAsked.filter == FNA3D_TEXTUREFILTER_POINT)
	{
		want = 1;
	}
	owlSharpOn = want;
	if (tex == owlTex0 && tex != &NullTexture)
	{
		FNA3D_SamplerState asked = owlAsked;
		OPENGL_VerifySampler((FNA3D_Renderer*) renderer, 0, (FNA3D_Texture*) tex, &asked);
	}
	if (MOJOSHADER_glProgramIsSprite())
	{
		MOJOSHADER_glProgramSpriteSize(want ? (float) tex->twod.width : 0.0f, want ? (float) tex->twod.height : 0.0f);
	}
}

static void OPENGL_ApplyVertexBufferBindings(
"""),
    (GL, '\tMOJOSHADER_glProgramReady();\n\tMOJOSHADER_glProgramViewportInfo(\n', '\tOwlSharpForDraw(renderer);\n\tMOJOSHADER_glProgramReady();\n\tMOJOSHADER_glProgramViewportInfo(\n'),
]

# SHARP is off on the Vita: on its GPU it cost 55-80 ms a frame (8-16 fps, package e60db3a40c068f62). 'sharp' applies only SHARP (PC test lib), 'all' both.
mode = sys.argv[2] if len(sys.argv) > 2 else ''
for path, old, new in {'sharp': SHARP, 'all': EDITS + SHARP}.get(mode, EDITS):
    p = f'{sys.argv[1]}/{path}'; s = open(p).read()
    if s.count(old) != 1: sys.exit(f'{path}: anchor found {s.count(old)} times: {old!r}')
    open(p, 'w').write(s.replace(old, new))

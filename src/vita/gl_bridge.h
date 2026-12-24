// Force-included into FNA3D and MojoShader for the PS Vita: SDL2 has no OpenGL there, so its GL calls go to gl_bridge.c, which drives
// vitaGL. Must stay free of includes, because it is read before SDL.h.
#ifndef OWL_GL_BRIDGE_H
#define OWL_GL_BRIDGE_H
#define SDL_GL_LoadLibrary OwlGL_LoadLibrary
#define SDL_GL_SetAttribute OwlGL_SetAttribute
#define SDL_GL_GetAttribute OwlGL_GetAttribute
#define SDL_GL_CreateContext OwlGL_CreateContext
#define SDL_GL_DeleteContext OwlGL_DeleteContext
#define SDL_GL_GetProcAddress OwlGL_GetProcAddress
#define SDL_GL_SwapWindow OwlGL_SwapWindow
#define SDL_GL_SetSwapInterval OwlGL_SetSwapInterval
#endif

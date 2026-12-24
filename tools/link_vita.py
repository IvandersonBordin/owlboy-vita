#!/usr/bin/env python3
"""Link build/vita/owlboy.elf from the objects in build/vita/objects.txt.
Two things the linker does not do alone: the game refers to native libraries weakly, which does not pull them out of a .a file, so the names
are asked for explicitly; and functions nobody implements get a small body that writes their name in the log (rt_undefined in main.cpp).
The names go to build/vita/undefined.txt."""
import os, re, subprocess, sys
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); O = os.environ.get('OWL_LINK_DIR') or R + '/build/vita'; os.chdir(O)  # OWL_LINK_DIR: kit builds
SDK = os.environ.get('VITASDK', os.path.expanduser('~/vitasdk')); g = SDK + '/bin/arm-vita-eabi-'
with open('objects.txt') as f: objs = f.read().split()   # one path per line, no white space inside (the kit scripts check this)
game = ['FNA3D', 'mojoshader', 'FAudio', 'theorafile']; lib = [f'lib/lib{n}.a' for n in game] + [SDK + '/arm-vita-eabi/lib/libSDL2.a']
sce = ('SceGxm SceDisplay SceAppMgr SceAppUtil SceCommonDialog SceSysmodule SceIofilemgr SceCtrl SceTouch SceMotion SceAudio SceAudioIn ScePower SceKernelDmacMgr '
       'SceLibKernel SceKernelThreadMgr SceKernelModulemgr SceProcessmgr SceRtc SceIme SceHid SceNet SceNetCtl ScePvf ScePgf').split()
libs = ['-lFNA3D', '-lmojoshader', '-lFAudio', '-ltheorafile', '-lSDL2', '-lvitaGL', '-lvitashark', '-lSceShaccCgExt', '-ltaihen_stub', '-lSceShaccCg_stub_weak',
        '-lmathneon', '-lfreetype', '-lpng16', '-lbz2', '-lz'] + [f'-l{n}_stub' for n in sce] + ['-lm']
def names(files, kinds):
    r = subprocess.run([g + 'nm', *files], capture_output=True, text=True, errors='replace')
    if r.returncode: sys.exit('nm failed (a missing or damaged library or object?): ' + r.stderr[-600:])   # an empty list would link silently without the libraries
    t = r.stdout
    return {l.split()[-1] for l in t.splitlines() if len(l.split()) >= 2 and l.split()[-2] in kinds}
wanted = sorted(names(objs, 'wU') & names(lib, 'TtWDBRV'))
wrap = ['SDL_GetPlatform', 'SDL_ShowSimpleMessageBox', 'SDL_GetWindowSizeInPixels', 'SDL_GetPrefPath',
        'SDL_OpenAudioDevice', 'SDL_GameControllerGetButton', 'SDL_GameControllerGetAxis',
        # timed by the parts report
        'FACTAudioEngine_DoWork', 'FNA3D_Clear', '_ZN6Owlboy6Sprite6UpdateEd',
        # timed by the load report
        'sceIoRead', 'sceIoOpen', '_ZN4K4os11Compression3LZ410LZ4Pickler8UnpickleEPN6System6Array1IhEEii', 'FNA3D_CreateTexture2D', 'FNA3D_SetTextureData2D',
        'OwlGL_UploadPalette', 'PortPrepacked', 'FAudio_fopen', 'sceClibMspaceMalloc', 'sceClibMspaceMemalign', 'sceClibMspaceRealloc', 'sceClibMspaceCalloc', 'sceClibMspaceFree', 'sceClibMspaceMallocStats', 'shark_compile_shader_extended']
def link(extra, options):
    args = objs + extra + [f'-Wl,-u,{n}' for n in wanted if n not in wrap] + [f'-Wl,--wrap={n}' for n in wrap]
    args += ['-Wl,-q', '-Wl,-z,nocopyreloc', '-Wl,--no-enum-size-warning', '-Wl,--gc-sections', '-Wl,--no-demangle', '-Wl,-Map,owlboy.map', *options,
             '-Llib', '-Lsysroot/lib', '-Wl,--start-group', *libs, '-Wl,--end-group',
             # libstdc++ refers to pthread weakly and drops every lock when a function is missing
             '-Wl,--whole-archive', '-lpthread', '-Wl,--no-whole-archive']
    with open('link.rsp', 'w') as f: f.write('\n'.join(args))
    return subprocess.run([g + 'g++', '-mcpu=cortex-a9', '-mfpu=neon', '-mfloat-abi=hard', '-mthumb', '@link.rsp', '-o', 'owlboy.elf'], capture_output=True, text=True, errors='replace')
r = link([], ['-Wl,--warn-unresolved-symbols'])
missing = sorted(set(re.findall(r"undefined reference to [`']([^']+)'", r.stderr)))
other = [l for l in r.stderr.splitlines() if 'undefined reference' not in l and 'In function' not in l and re.search(r'error|cannot find|multiple|overflow|truncated', l)]
if other or r.returncode: sys.exit('\n'.join(other[:15]) or r.stderr[-1500:])
open('undefined.txt', 'w').write('\n'.join(missing) + '\n')
# An unresolved plain C name is most likely a library we forgot, not a class the game never reaches.
plain = [n for n in missing if not n.startswith('_Z')]
if plain: print('C functions missing:', ' '.join(plain[:40]))
s = ['.syntax unified', '.thumb', '.text']
for i, n in enumerate(missing):
    s += [f'.global {n}', f'.type {n}, %function', '.thumb_func', f'{n}: push {{r3, lr}}', f' movw r0, #:lower16:.Ln{i}', f' movt r0, #:upper16:.Ln{i}', ' bl rt_undefined']
s += ['.section .rodata'] + [f'.Ln{i}: .asciz "{n}"' for i, n in enumerate(missing)]
open('undefined.S', 'w').write('\n'.join(s) + '\n')
subprocess.run([g + 'gcc', '-mcpu=cortex-a9', '-mthumb', '-c', 'undefined.S', '-o', 'undefined.o'], check=True)
r = link(['undefined.o'], [])
if r.returncode: sys.exit(r.stderr[-2500:])
# vita-elf-create puts the import tables (about 4.5 KB) between the code and the data, which start on a 64 KB boundary: by chance the gap can be too small.
def gap():
    t = subprocess.run([g + 'readelf', '-lW', 'owlboy.elf'], capture_output=True, text=True).stdout
    code, data = [l.split() for l in t.splitlines() if l.split()[:1] == ['LOAD']]
    return int(data[2], 16) - int(code[2], 16) - int(code[5], 16)
if gap() < 0x3000:
    print(f'only {gap()} bytes between code and data: linking again with 16 KB more')
    open('undefined.S', 'a').write('.space 0x4000\n')
    subprocess.run([g + 'gcc', '-mcpu=cortex-a9', '-mthumb', '-c', 'undefined.S', '-o', 'undefined.o'], check=True)
    r = link(['undefined.o'], [])
    if r.returncode or gap() < 0x3000: sys.exit(r.stderr[-2500:] or 'still no room for the import tables')
# A replacement that is missing would end the game at its first call; the linker does not complain about it.
defined = names(['owlboy.elf'], 'T')   # once: nm on the 63 MB ELF takes seconds under Wine
absent = [n for n in wrap if f'__wrap_{n}' in missing or f'__wrap_{n}' not in defined]
if absent: sys.exit('not in main.cpp: ' + ' '.join('__wrap_' + n for n in absent))
print(f'{len(wanted)} library functions used, {len(missing)} names nobody implements')
print(subprocess.run([g + 'size', 'owlboy.elf'], capture_output=True, text=True).stdout.strip())

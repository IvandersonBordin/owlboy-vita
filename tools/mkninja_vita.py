#!/usr/bin/env python3
"""Write build/vita/build.ninja: the translated game and the runtime compiled for the PS Vita (32-bit ARM).
Everything is built for speed: 85 MB of memory stayed free with the generated code at -Os. OPT changes the generated code."""
import glob, os
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); B = R + '/build'; O = B + '/vita'
SDK = os.environ.get('VITASDK', os.path.expanduser('~/vitasdk')); GC = B + '/third_party/ladxhd-vita/vita/third_party/bdwgc'
os.makedirs(O + '/pch', exist_ok=True)
arch = '-mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -mthumb -ffunction-sections -fdata-sections'
cxx = (f'-std=gnu++20 {arch} -g0 -w -fwrapv -fno-strict-aliasing -fno-delete-null-pointer-checks -fnon-call-exceptions -ffp-contract=off '
       f'-DOWL_THREADS=0 -fmax-errors=0 -ftemplate-backtrace-limit=1 -fno-diagnostics-show-caret '
       f'-I{R}/src/runtime/include -I{B}/portinc -I{B}/gen/src -I{B}/vita/sysroot/include -I{B}/vita/sysroot/include/freetype2')
opt = os.environ.get('OPT') or '-O2'
# OWL_RELEASE=1: the release build (no test tools, see docs/builder.md). Only the runtime, the host program and the GL bridge read it, so
# the generated code is not recompiled when it changes.
rel = ' -DOWL_RELEASE' if os.environ.get('OWL_RELEASE') == '1' else ''
g = f'{SDK}/bin/arm-vita-eabi-'
out = [f'cxx = {cxx}', f'opt = {opt}',
       f'rule pch\n  description = pch\n  command = {g}g++ $cxx $opt -MMD -MF $out.d -x c++-header $in -o $out\n  depfile = $out.d\n  deps = gcc',
       f'rule cc\n  description = cc $out\n  command = {g}g++ $cxx $opt -include pch/types.h -MMD -MF $out.d -c $in -o $out 2> $out.log\n  depfile = $out.d\n  deps = gcc',
       f'rule rt\n  description = rt $out\n  command = {g}g++ $cxx -O2 -fsigned-char{rel} -MMD -MF $out.d -c $in -o $out 2> $out.log\n  depfile = $out.d\n  deps = gcc',
       f'build pch/types.h.gch: pch {B}/gen/src/types.h']
objs = []
for f in sorted(glob.glob(B + '/gen/src/*.cpp')):
    o = 'gen/' + os.path.basename(f)[:-4] + '.o'; objs.append(o); out.append(f'build {o}: cc {f} | pch/types.h.gch')
for f in sorted(glob.glob(R + '/src/runtime/src/*.cpp')):
    o = 'rt/' + os.path.basename(f)[:-4] + '.o'; objs.append(o); out.append(f'build {o}: rt {f}')
for n, f in (('main', 'src/vita/main.cpp'), ('shells', 'src/port/shells.cpp')):
    objs.append(f'host/{n}.o'); out.append(f'build host/{n}.o: rt {R}/{f}')
objs.append('host/timing.o'); out.append(f'build host/timing.o: cc {R}/src/vita/timing.cpp | pch/types.h.gch')
objs.append('host/audio_cache.o'); out.append(f'build host/audio_cache.o: rt {R}/src/vita/audio_cache.cpp')
# The collector, single-threaded: see src/vita/main.cpp for the stack and the global variables.
out += [f'rule gc\n  description = collector\n  command = {g}gcc {arch} -O2 -w -DGC_DISABLE_INCREMENTAL -DNO_EXECUTE_PERMISSION -DALL_INTERIOR_POINTERS -DLARGE_CONFIG '
        f'-DHAVE_BUILTIN_UNWIND_INIT -DNO_GETCONTEXT -DGC_DONT_REGISTER_MAIN_STATIC_DATA -I{GC}/include -c $in -o $out',
        f'build host/gc.o: gc {GC}/extra/gc.c',
        f'rule gl\n  description = gl bridge\n  command = {g}gcc {arch} -O2 -std=gnu11 -Wall -fno-short-enums{rel} -I{O}/include -I{O}/sysroot/include -I{SDK}/arm-vita-eabi/include/SDL2 -c $in -o $out\n',
        f'build host/gl_bridge.o: gl {R}/src/vita/gl_bridge.c | {R}/src/vita/gl_bridge.h {R}/src/vita/palette.h']
objs += ['host/gc.o', 'host/gl_bridge.o']
open(O + '/objects.txt', 'w').write('\n'.join(objs) + '\n')
out += ['build objs: phony ' + ' '.join(objs), 'default objs']
open(O + '/build.ninja', 'w').write('\n'.join(out) + '\n')

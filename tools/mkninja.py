#!/usr/bin/env python3
"""Write build/pc/build.ninja for the PC build of the translated game. Usage: python3 -I tools/mkninja.py [opt flags]"""
import glob, os, sys
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); B = R + '/build'; O = B + '/pc'
GC = B + '/third_party/ladxhd-vita/vita/third_party/bdwgc'
os.makedirs(O, exist_ok=True)
opt = ' '.join(sys.argv[1:]) or os.environ.get('OPT') or '-O1'
cxx = f'-std=gnu++20 {opt} -g1 -w -pthread -fwrapv -fno-strict-aliasing -fno-delete-null-pointer-checks -fnon-call-exceptions -fasynchronous-unwind-tables -ffp-contract=off -fno-pie -DOWL_THREADS=1 -fmax-errors=0 -ftemplate-backtrace-limit=1 -fno-diagnostics-show-caret'
inc = f'-I{R}/src/runtime/include -I{B}/portinc -I{B}/gen/src -idirafter /usr/include/freetype2'
out = [f'cxx = {cxx} {inc}', f'gcf = -O2 -g1 -w -pthread -fno-pie -DGC_THREADS -DTHREAD_LOCAL_ALLOC -DPARALLEL_MARK=0 -DNO_EXECUTE_PERMISSION -I{GC}/include',
       'rule pch\n  description = pch $out\n  command = g++ $cxx -MMD -MF $out.d -x c++-header $in -o $out\n  depfile = $out.d\n  deps = gcc',
       'rule cc\n  description = cc $out\n  command = g++ $cxx -include pch/types.h -MMD -MF $out.d -c $in -o $out 2> $out.log\n  depfile = $out.d\n  deps = gcc',
       'rule rt\n  description = rt $out\n  command = g++ $cxx -MMD -MF $out.d -c $in -o $out\n  depfile = $out.d\n  deps = gcc',
       'rule gc\n  description = gc $out\n  command = gcc $gcf -c $in -o $out',
       'rule link\n  description = link $out\n  command = g++ -no-pie -pthread -rdynamic @$out.rsp $libs -o $out 2> $out.log\n  rspfile = $out.rsp\n  rspfile_content = $in',
       f'build pch/types.h.gch: pch {B}/gen/src/types.h']
objs = []
for f in sorted(glob.glob(B + '/gen/src/*.cpp')):
    o = 'gen/' + os.path.basename(f)[:-4] + '.o'; objs.append(o); out.append(f'build {o}: cc {f} | pch/types.h.gch')
for f in sorted(glob.glob(R + '/src/runtime/src/*.cpp')) + sorted(glob.glob(R + '/src/port/*.cpp')):
    o = 'rt/' + os.path.basename(f)[:-4] + '.o'; objs.append(o); out.append(f'build {o}: rt {f}')
out.append(f'build rt/gc.o: gc {GC}/extra/gc.c'); objs.append('rt/gc.o')
L = B + '/game/lib64'
libs = f'-Wl,-rpath,{L} {L}/libFNA3D.so.0 {L}/libFAudio.so.0 {L}/libSDL2-2.0.so.0 {L}/libtheorafile.so {L}/libfreetype.so.6 -lz -ldl -Wl,--warn-unresolved-symbols -Wl,--unresolved-symbols=ignore-all'
out += [f'build owlboy: link {" ".join(objs)}\n  libs = {libs}', 'build objs: phony ' + ' '.join(objs), 'default owlboy']
open(O + '/build.ninja', 'w').write('\n'.join(out) + '\n')

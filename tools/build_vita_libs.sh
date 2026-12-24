#!/bin/bash
# Build the open-source libraries the game needs for the PS Vita, from their original sources, into build/vita/lib.
# Usage: tools/build_vita_libs.sh [vitagl|faudio|theora|fna3d ...]   (no names = all). Nothing is installed into the VitaSDK.
# Packages that the VitaSDK offers but is missing here (zlib, freetype, vitaShaRK ...) are unpacked in build/vita/sysroot.
cd "$(dirname "$0")/.."; root=$PWD; v=$root/build/vita; s=$v/src; export VITASDK=${VITASDK:-$HOME/vitasdk} PATH="${VITASDK:-$HOME/vitasdk}/bin:$PATH"
mkdir -p $s $v/lib $v/log $v/include; [ $# -gt 0 ] || set -- vitagl faudio theora fna3d
fetch() { [ "$(git -C $s/$1 rev-parse HEAD 2>/dev/null)" = "$3" ] || { rm -rf $s/$1; git init -q $s/$1 && git -C $s/$1 fetch -q --depth 1 $2 $3 && git -C $s/$1 checkout -q FETCH_HEAD && git -C $s/$1 submodule update -q --init --depth 1; }; }   # <name> <url> <full commit>: re-fetched when the pin changes
# FNA passes every enum as a 4-byte int; this compiler would store small ones in one byte.
cm=(-G Ninja -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF -DBUILD_SDL3=OFF
  -DSDL2_INCLUDE_DIRS=$VITASDK/arm-vita-eabi/include/SDL2 -DSDL2_LIBRARIES=SDL2)
vitagl() { fetch vitaGL-up https://github.com/Rinnegatamante/vitaGL 0346b5fb3c2dbaef4cc8ab55073a4bf8dbdd2c9c
  rm -rf $s/vitaGL-vita; cp -r $s/vitaGL-up $s/vitaGL-vita; make -C $s/vitaGL-vita clean > /dev/null; python3 -I $root/tools/patch_vitagl.py $s/vitaGL-vita &&
  make -C $s/vitaGL-vita -j8 NO_DEBUG=1 HAVE_SHADER_CACHE=1 HAVE_VERTEX_LAYOUT_CACHE=1 NO_SPLASHSCREEN=1 CFLAGS_EXTRA="-I'$v/sysroot/include'" CPATH="$v/sysroot/include" && cp $s/vitaGL-vita/libvitaGL.a $v/lib/ && cp $s/vitaGL-vita/source/vitaGL.h $v/include/; }
faudio() { fetch FAudio https://github.com/FNA-XNA/FAudio fc207d37223bc93d8e00e0db6f679b289d08e8e3
  cmake -S $s/FAudio -B $v/b-faudio "${cm[@]}" -DXNASONG=ON -DFAUDIO_INSTALL=OFF -DCMAKE_C_FLAGS=-fno-short-enums && cmake --build $v/b-faudio -j 6 && cp $v/b-faudio/libFAudio.a $v/lib/; }
theora() { fetch Theorafile https://github.com/FNA-XNA/Theorafile 70fef0f8f38727da61039a23c7003f481f583e1c
  mkdir -p $v/b-theora; (cd $s/Theorafile && for f in theorafile.c $(sed -n '/TFSRC/,/^$/p' Makefile | grep -oE "lib/[^ ]+\.c"); do
    o=$v/b-theora/$(echo $f | tr / _).o; arm-vita-eabi-gcc -O2 -fno-short-enums -mcpu=cortex-a9 -mfpu=neon -w -I. -Ilib -Ilib/ogg -Ilib/vorbis -Ilib/theora -c $f -o $o || exit 1; done) && rm -f $v/lib/libtheorafile.a && arm-vita-eabi-ar rcs $v/lib/libtheorafile.a $v/b-theora/*.o; }
fna3d() { fetch FNA3D https://github.com/FNA-XNA/FNA3D 86e6472a909664747c033f94575da96fd97a6a48; rm -rf $s/FNA3D-vita; cp -r $s/FNA3D $s/FNA3D-vita
  python3 -I $root/tools/patch_fna3d.py $s/FNA3D-vita && cmake -S $s/FNA3D-vita -B $v/b-fna3d "${cm[@]}" -DCMAKE_C_FLAGS="-fno-short-enums -include $root/src/vita/gl_bridge.h -DSUPPORT_PROFILE_HLSL=0 -DSUPPORT_PROFILE_METAL=0 -DSUPPORT_PROFILE_SPIRV=0 -DSUPPORT_PROFILE_GLSPIRV=0 -DSUPPORT_PROFILE_ARB1=0 -DSUPPORT_PROFILE_ARB1_NV=0" &&
  cmake --build $v/b-fna3d -j 6 && cp $v/b-fna3d/libFNA3D.a $v/b-fna3d/libmojoshader.a $v/lib/; }
for l in "$@"; do ( $l > $v/log/$l.log 2>&1 && echo "$l ok" || { echo "$l FAILED"; grep -E "error|Error|\*\*\*" $v/log/$l.log | head -8; } ) & done; wait

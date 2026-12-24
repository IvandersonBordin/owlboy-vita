#!/bin/bash
# Build owlboy.vpk on a player's computer: compile only what comes from the game (the generated C++, shells.cpp, timing.cpp), link it with
# the kit made by tools/release_kit.sh (libraries and runtime objects) and pack the VPK. Nothing is read from build/vita or the source tree.
# Usage: build_from_kit.sh <kit dir> <generated src dir> <out dir> [jobs]    (default 8 jobs)
# The generated src dir holds types.h and the *.cpp; stubs.h (empty shells of missing types, made by the translation) is looked for in it, in
# $PORTINC and in <generated src dir>/../portinc. OWL_TEXTURES (folder with Pack-header.pak and Pack-body.pak of the player's game)
# makes the LiveArea pictures from the game's logo; without it the VPK gets plain placeholder pictures. Needs VitaSDK ($VITASDK), ninja, python3.
# The kit holds the release build of the runtime, main.cpp and the GL bridge (OWL_RELEASE, see tools/release_kit.sh): no test tools.
set -euo pipefail
[ $# -ge 3 ] || { echo "usage: $0 <kit dir> <generated src dir> <out dir> [jobs]"; exit 2; }
kit=$(cd "$1" && pwd); gen=$(cd "$2" && pwd); mkdir -p "$3"; out=$(cd "$3" && pwd); J=${4:-8}
export VITASDK=${VITASDK:-$HOME/vitasdk} PATH="${VITASDK:-$HOME/vitasdk}/bin:$PATH"
command -v ninja > /dev/null && command -v arm-vita-eabi-g++ > /dev/null || { echo "ninja and VitaSDK (\$VITASDK) are needed"; exit 1; }
printf %s "$kit$gen$out" | grep -q '[[:space:]$"'"'"'`]' && { echo "the folders must not contain spaces or quote characters (the linker reads a plain list of paths)"; exit 1; }
[ -f "$gen/types.h" ] && [ -f "$kit/lib/libvitaGL.a" ] || { echo "not a generated source dir or not a kit"; exit 1; }
portinc=""; for d in "$gen" "${PORTINC:-}" "$gen/../portinc"; do [ -n "$d" ] && [ -f "$d/stubs.h" ] && { portinc=$(cd "$d" && pwd); break; }; done
[ -n "$portinc" ] || { echo "stubs.h not found (looked in the generated dir, \$PORTINC, ../portinc)"; exit 1; }
mkdir -p "$out/pch" "$out/gen" "$out/host" "$out/log"; ln -sfn "$kit/lib" "$out/lib"; ln -sfn "$kit/sysroot" "$out/sysroot"
cmp -s "$gen/types.h" "$out/pch/types.h" || cp "$gen/types.h" "$out/pch/types.h"
g=$VITASDK/bin/arm-vita-eabi-
arch="-mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -mthumb -ffunction-sections -fdata-sections"
cxx="-std=gnu++20 $arch -g0 -w -fwrapv -fno-strict-aliasing -fno-delete-null-pointer-checks -fnon-call-exceptions -ffp-contract=off -DOWL_THREADS=0 -fmax-errors=0 -ftemplate-backtrace-limit=1 -fno-diagnostics-show-caret -I$kit/include -I$portinc -I$gen -I$kit/sysroot/include -I$kit/sysroot/include/freetype2"
{
  echo "cxx = $cxx"; echo "opt = ${OPT:--O2}"
  printf 'rule pch\n  description = pch\n  command = %sg++ $cxx $opt -MMD -MF $out.d -x c++-header $in -o $out\n  depfile = $out.d\n  deps = gcc\n' "$g"
  printf 'rule cc\n  description = cc $out\n  command = %sg++ $cxx $opt -include pch/types.h -MMD -MF $out.d -c $in -o $out 2> $out.log\n  depfile = $out.d\n  deps = gcc\n' "$g"
  printf 'rule rt\n  description = rt $out\n  command = %sg++ $cxx -O2 -fsigned-char -MMD -MF $out.d -c $in -o $out 2> $out.log\n  depfile = $out.d\n  deps = gcc\n' "$g"
  echo "build pch/types.h.gch: pch $gen/types.h"
  objs=()
  for f in $(ls "$gen"/*.cpp | sort); do o=gen/$(basename "${f%.cpp}").o; objs+=("$o"); echo "build $o: cc $f | pch/types.h.gch"; done
  echo "build host/shells.o: rt $kit/src/shells.cpp"; echo "build host/timing.o: cc $kit/src/timing.cpp | pch/types.h.gch"
  echo "build objs: phony ${objs[*]} host/shells.o host/timing.o"; echo "default objs"
} > "$out/build.ninja"
(cd "$out" && ninja -j "$J" -k 0 > log/objects.log 2>&1) || { grep -h "error:" "$out"/{gen,host}/*.log 2>/dev/null | cut -c1-220 | head -12; tail -3 "$out/log/objects.log"; exit 1; }
# Link order as in tools/mkninja_vita.py: generated code, runtime, main, shells, timing, audio cache, collector, GL bridge.
{ ls "$out"/gen/*.o | sort; ls "$kit"/obj/rt/*.o | sort; echo "$kit/obj/main.o"; echo "$out/host/shells.o"; echo "$out/host/timing.o"; echo "$kit/obj/audio_cache.o"
  echo "$kit/obj/gc.o"; echo "$kit/obj/gl_bridge.o"; } > "$out/objects.txt"
OWL_LINK_DIR=$out python3 "$kit/tools/link_vita.py"
cd "$out"
arm-vita-eabi-strip -g owlboy.elf -o owlboy-s.elf
vita-elf-create owlboy-s.elf owlboy.velf > log/elf-create.log 2>&1 || { tail -5 log/elf-create.log; exit 1; }
vita-make-fself -c owlboy.velf eboot.bin
vita-mksfoex -d ATTRIBUTE2=12 -s APP_VER=00.10 -s TITLE_ID=OWLB00001 "Owlboy" param.sfo
rm -rf vpk; mkdir -p vpk/sce_sys; python3 "$kit/tools/make_placeholder_assets.py" vpk/sce_sys > /dev/null
[ -z "${OWL_TEXTURES:-}" ] || python3 "$kit/tools/vita_art.py" vpk/sce_sys
add=(); while read -r f; do add+=(-a "vpk/sce_sys/$f=sce_sys/$f"); done < <(cd vpk/sce_sys && find . -type f -printf '%P\n' | sort)
rm -f owlboy.vpk; vita-pack-vpk -s param.sfo -b eboot.bin "${add[@]}" owlboy.vpk
python3 "$kit/tools/check_vpk.py" owlboy.vpk
ls -l owlboy.vpk eboot.bin; sha256sum owlboy.vpk | cut -c1-16

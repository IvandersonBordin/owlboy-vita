#!/bin/bash
# Build the "kit": everything the Vita build needs that is NOT derived from the game, from pinned public sources plus our own code.
#   build/release/owlboy-vita-kit.tar.xz      libraries, runtime objects, headers, helper scripts (used by tools/build_from_kit.sh)
#   build/release/owlboy-vita-sources.tar.xz  the exact source of every library in the kit (LGPL/GPL compliance) and our patch scripts
#   build/release/manifest.txt                name, version, licence and sha256 of each part and file
# Also build/release/owlboy-vita-pctools.tar.xz: our PC-side programs as framework-dependent .NET builds (decomp, cs2cpp, pack: they run on any
# machine that has the .NET 10 runtime, Linux or Windows) plus the source edits (src/port/edits). Made with the .NET 10 SDK in $DOTNET_ROOT
# (default build/dotnet10). PCTOOLS_ONLY=1 makes just that archive, not the Vita libraries.
# Usage: tools/release_kit.sh [jobs]    (default 8). Needs VitaSDK ($VITASDK or ~/vitasdk), the VitaSDK package files unpacked in
# $SYSROOT (default build/vita/sysroot) and git. Sources come from build/release/cache (cloned from the pinned URLs; build/vita/src seeds it).
# Not in the kit, because they need the generated headers (the game's types): src/vita/timing.cpp, the precompiled header, src/port/shells.cpp
# (includes the generated stubs.h) and the generated sources. They are only shipped as source, and compiled on the player's computer.
set -euo pipefail
cd "$(dirname "$0")/.."; root=$PWD; J=${1:-8}
export VITASDK=${VITASDK:-$HOME/vitasdk} PATH="${VITASDK:-$HOME/vitasdk}/bin:$PATH"
# A release must come from a committed tree: the sources archive and the public repository must match the objects (ALLOW_DIRTY=1 for a trial).
if [ -z "${ALLOW_DIRTY:-}" ] && [ -n "$(git status --porcelain)" ]; then echo "working tree is not clean: commit first (or ALLOW_DIRTY=1 for a trial kit)"; exit 1; fi
commit=$(git rev-parse HEAD)
rel=$root/build/release; cache=$rel/cache; w=$rel/work; kit=$w/kit; S=$w/src; SYS=${SYSROOT:-$root/build/vita/sysroot}
# licenses_common <dest>: the texts that go with every archive (ours: GPL-3.0, notices, the licences kept in licenses/).
licenses_common() {
  mkdir -p "$1"; cp "$root/LICENSE" "$1/GPL-3.0.txt"; cp "$root/THIRD_PARTY_NOTICES.md" "$1/"; cp "$root"/licenses/* "$1/"
  cp "$root/src/LICENSE.ladxhd-vita" "$1/ladxhd-vita-MIT.txt"
}
# check_private <path>...: no home folder, user path or e-mail of this machine inside (also looks inside the archives).
check_private() { python3 -I "$root/tools/check_private.py" "$@"; }
# The PC programs (no game content in them): published framework-dependent, the same files serve Linux and Windows.
pctools() {
  local dn=${DOTNET_ROOT:-$root/build/dotnet10} pw=$rel/pctools-work p
  [ -x "$dn/dotnet" ] || { echo "no .NET SDK in $dn (set DOTNET_ROOT)"; exit 1; }
  export DOTNET_ROOT=$dn DOTNET_CLI_HOME=${DOTNET_CLI_HOME:-$root/build/dotnet-home} NUGET_PACKAGES=${NUGET_PACKAGES:-$root/build/nuget} DOTNET_CLI_TELEMETRY_OPTOUT=1 DOTNET_NOLOGO=1
  rm -rf "$pw"; mkdir -p "$pw/pctools/edits"
  for p in decomp cs2cpp pack; do
    rm -rf "$root/src/$p/obj" "$root/src/$p/bin"   # a stale obj/ would keep old paths and the old .pdb name
    # all three target net10.0; RollForward=Major lets them also run where only a newer major runtime is installed
    "$dn/dotnet" publish "$root/src/$p" -c Release -o "$pw/pctools/$p" -p:RestoreLockedMode=true -p:UseAppHost=false -p:DebugType=none -p:DebugSymbols=false -p:PathMap="$root=/src" -p:SatelliteResourceLanguages=en -p:RollForward=Major > "$pw/$p.log" 2>&1 || { tail -5 "$pw/$p.log"; exit 1; }
  done
  cp "$root"/src/port/edits/*.txt "$pw/pctools/edits/"; licenses_common "$pw/pctools/licenses"
  cat > "$pw/pctools/README.txt" <<EOT
Owlboy Vita PC programs (GPL-3.0, ours; source commit $commit), framework-dependent: run with "dotnet <name>/<name>.dll". They hold nothing from the game.
decomp: Owlboy decompiler front end (ICSharpCode.Decompiler, MIT)   cs2cpp: C# to C++ translator (Roslyn, MIT)
pack: Pack-vita.pak maker (K4os.Compression.LZ4, MIT)   edits: our source edits, applied by cs2cpp (PATCH_DIR)
EOT
  check_private "$pw/pctools"
  (cd "$pw/pctools" && tar --sort=name --owner=0 --group=0 --numeric-owner --mtime=@0 -cf - . | XZ_OPT="-6 -T$J" xz -c) > "$rel/owlboy-vita-pctools.tar.xz.tmp"
  check_private "$rel/owlboy-vita-pctools.tar.xz.tmp"
  mv "$rel/owlboy-vita-pctools.tar.xz.tmp" "$rel/owlboy-vita-pctools.tar.xz"
  ls -l "$rel/owlboy-vita-pctools.tar.xz"; sha256sum "$rel/owlboy-vita-pctools.tar.xz"
}
[ -z "${PCTOOLS_ONLY:-}" ] || { mkdir -p "$rel"; pctools; exit 0; }
GC=$root/build/third_party/ladxhd-vita/vita/third_party/bdwgc
[ -d "$SYS/include" ] && [ -d "$GC" ] || { echo "missing $SYS or $GC"; exit 1; }
rm -rf "$w"; mkdir -p "$cache" "$S" "$kit"/{lib,obj/rt,include,sysroot,src,tools} "$w/log"
VGL=0346b5fb3c2dbaef4cc8ab55073a4bf8dbdd2c9c; FAU=fc207d37223bc93d8e00e0db6f679b289d08e8e3; THEO=70fef0f8f38727da61039a23c7003f481f583e1c; FNA=86e6472a909664747c033f94575da96fd97a6a48

# clone <name> <url> <seed dir or ->: a cached clone, seeded from a local checkout when there is one
clone() { [ -d "$cache/$1/.git" ] || { if [ "$3" != - ] && [ -e "$3" ]; then git clone -q --no-checkout "$3" "$cache/$1"; else git clone -q --no-checkout "$2" "$cache/$1"; fi; }; }
# export <name> <commit> <dest>: the files of one commit, no .git
export_src() { git -C "$cache/$1" cat-file -e "$2^{commit}" 2>/dev/null || git -C "$cache/$1" fetch -q "$4" "$2" 2>/dev/null; git -C "$cache/$1" cat-file -e "$2^{commit}" 2>/dev/null || { echo "commit $2 not in $1"; exit 1; }; mkdir -p "$3"; git -C "$cache/$1" archive "$2" | tar -x -C "$3"; }   # <name> <commit> <dest> <url>: fetches the commit when the cache lacks it
sd=$root/build/vita/src
clone vitaGL https://github.com/Rinnegatamante/vitaGL "$sd/vitaGL-up"; clone FAudio https://github.com/FNA-XNA/FAudio "$sd/FAudio"
clone Theorafile https://github.com/FNA-XNA/Theorafile "$sd/Theorafile"; clone FNA3D https://github.com/FNA-XNA/FNA3D "$sd/FNA3D"
clone mojoshader https://github.com/icculus/mojoshader "$sd/FNA3D/MojoShader"
export_src vitaGL $VGL "$S/vitaGL" https://github.com/Rinnegatamante/vitaGL; export_src FAudio $FAU "$S/FAudio" https://github.com/FNA-XNA/FAudio
export_src Theorafile $THEO "$S/Theorafile" https://github.com/FNA-XNA/Theorafile; export_src FNA3D $FNA "$S/FNA3D" https://github.com/FNA-XNA/FNA3D
MOJO=$(git -C "$cache/FNA3D" ls-tree $FNA MojoShader | awk '{print $3}'); export_src mojoshader "$MOJO" "$S/FNA3D/MojoShader" https://github.com/icculus/mojoshader
echo "sources exported (mojoshader $MOJO)"

# Pristine copies go to the sources archive; the patched copies are built.
mkdir -p "$w/build"; for n in vitaGL FNA3D; do cp -r "$S/$n" "$w/build/$n"; done; cp -r "$S/FAudio" "$w/build/FAudio"
python3 -I tools/patch_vitagl.py "$w/build/vitaGL"; python3 -I tools/patch_fna3d.py "$w/build/FNA3D"
arch="-mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -mthumb -ffunction-sections -fdata-sections"
cm=(-G Ninja -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF -DBUILD_SDL3=OFF
  -DSDL2_INCLUDE_DIRS=$VITASDK/arm-vita-eabi/include/SDL2 -DSDL2_LIBRARIES=SDL2)
make -C "$w/build/vitaGL" clean > /dev/null 2>&1 || true
make -C "$w/build/vitaGL" -j"$J" NO_DEBUG=1 HAVE_SHADER_CACHE=1 HAVE_VERTEX_LAYOUT_CACHE=1 NO_SPLASHSCREEN=1 CFLAGS_EXTRA="-I'$SYS/include' -ffile-prefix-map='$w'=/build -ffile-prefix-map='$VITASDK'=/vitasdk" CPATH="$SYS/include" > "$w/log/vitagl.log" 2>&1 || { tail -5 "$w/log/vitagl.log"; exit 1; }
cp "$w/build/vitaGL/libvitaGL.a" "$kit/lib/"; cp "$w/build/vitaGL/source/vitaGL.h" "$kit/include/"
cmake -S "$w/build/FAudio" -B "$w/b-faudio" "${cm[@]}" -DXNASONG=ON -DFAUDIO_INSTALL=OFF -DCMAKE_C_FLAGS=-fno-short-enums > "$w/log/faudio.log" 2>&1 && cmake --build "$w/b-faudio" -j"$J" >> "$w/log/faudio.log" 2>&1 || { tail -5 "$w/log/faudio.log"; exit 1; }
cp "$w/b-faudio/libFAudio.a" "$kit/lib/"
cmake -S "$w/build/FNA3D" -B "$w/b-fna3d" "${cm[@]}" -DCMAKE_C_FLAGS="-fno-short-enums -include ${root// /\\ }/src/vita/gl_bridge.h -DSUPPORT_PROFILE_HLSL=0 -DSUPPORT_PROFILE_METAL=0 -DSUPPORT_PROFILE_SPIRV=0 -DSUPPORT_PROFILE_GLSPIRV=0 -DSUPPORT_PROFILE_ARB1=0 -DSUPPORT_PROFILE_ARB1_NV=0" > "$w/log/fna3d.log" 2>&1 &&
  cmake --build "$w/b-fna3d" -j"$J" >> "$w/log/fna3d.log" 2>&1 || { tail -5 "$w/log/fna3d.log"; exit 1; }
cp "$w/b-fna3d/libFNA3D.a" "$w/b-fna3d/libmojoshader.a" "$kit/lib/"
mkdir -p "$w/b-theora"; (cd "$S/Theorafile" && for f in theorafile.c $(sed -n '/TFSRC/,/^$/p' Makefile | grep -oE "lib/[^ ]+\.c"); do
  arm-vita-eabi-gcc -O2 -fno-short-enums -mcpu=cortex-a9 -mfpu=neon -w -I. -Ilib -Ilib/ogg -Ilib/vorbis -Ilib/theora -c $f -o "$w/b-theora/$(echo $f | tr / _).o" || exit 1; done) && arm-vita-eabi-ar rcs "$kit/lib/libtheorafile.a" "$w"/b-theora/*.o
echo "libraries built"

# Runtime and host objects: same flags as tools/mkninja_vita.py, but without the generated headers (they must not need them).
# The kit is the release build: OWL_RELEASE leaves out the frame counter, the test files and the reports (OWL_RELEASE=0 tools/release_kit.sh keeps them).
rflag=(); [ "${OWL_RELEASE:-1}" = 0 ] || rflag=(-DOWL_RELEASE)
pm=("-ffile-prefix-map=$root=/src" "-ffile-prefix-map=$VITASDK=/vitasdk")   # no build paths in __FILE__ strings
cxx=("${pm[@]}" -std=gnu++20 $arch -g0 -w -fwrapv -fno-strict-aliasing -fno-delete-null-pointer-checks -fnon-call-exceptions -ffp-contract=off -DOWL_THREADS=0 -fmax-errors=0 -fno-diagnostics-show-caret "-I$root/src/runtime/include" "-I$SYS/include" "-I$SYS/include/freetype2")
g=$VITASDK/bin/arm-vita-eabi-
jobs_file=$w/jobs.txt; : > "$jobs_file"
job() { printf '%q ' "$@" >> "$jobs_file"; echo >> "$jobs_file"; }   # one shell-quoted command per line (paths may hold spaces)
for f in "$root"/src/runtime/src/*.cpp; do job "${g}g++" "${cxx[@]}" "${rflag[@]}" -O2 -fsigned-char -c "$f" -o "$kit/obj/rt/$(basename "${f%.cpp}").o"; done
for f in "$root/src/vita/main.cpp" "$root/src/vita/audio_cache.cpp"; do job "${g}g++" "${cxx[@]}" "${rflag[@]}" "-DOWL_VERSION=\"0.1.0 beta ${commit:0:7}\"" -O2 -fsigned-char -c "$f" -o "$kit/obj/$(basename "${f%.cpp}").o"; done
job "${g}gcc" "${pm[@]}" $arch -O2 -w -DGC_DISABLE_INCREMENTAL -DNO_EXECUTE_PERMISSION -DALL_INTERIOR_POINTERS -DLARGE_CONFIG -DHAVE_BUILTIN_UNWIND_INIT -DNO_GETCONTEXT -DGC_DONT_REGISTER_MAIN_STATIC_DATA "-I$GC/include" -c "$GC/extra/gc.c" -o "$kit/obj/gc.o"
job "${g}gcc" "${pm[@]}" $arch -O2 -std=gnu11 -Wall -fno-short-enums "${rflag[@]}" "-I$kit/include" "-I$SYS/include" "-I$VITASDK/arm-vita-eabi/include/SDL2" -c "$root/src/vita/gl_bridge.c" -o "$kit/obj/gl_bridge.o"
xargs -d '\n' -P "$J" -I{} bash -c '{}' < "$jobs_file" || { echo "object compile failed"; exit 1; }
echo "objects built"

# Headers, helper scripts and the sources that must be compiled on the player's side.
cp -r "$root/src/runtime/include/rt" "$kit/include/rt"
cp -r "$SYS/include" "$kit/sysroot/include"; cp -r "$SYS/lib" "$kit/sysroot/lib"; rm -rf "$kit/sysroot/lib"/{cmake,pkgconfig}
cp "$root/src/vita/timing.cpp" "$root/src/vita/timing.h" "$root/src/vita/audio_cache.h" "$root/src/port/shells.cpp" "$kit/src/"
cp "$root/tools/link_vita.py" "$root/tools/vita_art.py" "$root/tools/build_from_kit.sh" "$root/.agents/skills/vita-port/scripts/check_vpk.py" "$root/.agents/skills/vita-port/scripts/make_placeholder_assets.py" "$kit/tools/"
[ -f "$GC/README.md" ] && cp "$GC/README.md" "$kit/BDWGC-README.md"
# Licence texts (I3): ours, the saved ones (licenses/) and those that come with the pinned sources.
licenses_common "$kit/licenses"
cp "$S/vitaGL/COPYING" "$kit/licenses/vitaGL-COPYING-GPL.txt"; cp "$S/vitaGL/COPYING.LESSER" "$kit/licenses/vitaGL-LGPL-3.0.txt"
cp "$S/FNA3D/LICENSE" "$kit/licenses/FNA3D-LICENSE.txt"; cp "$S/FNA3D/MojoShader/LICENSE.txt" "$kit/licenses/MojoShader-LICENSE.txt"
cp "$S/FAudio/LICENSE" "$kit/licenses/FAudio-LICENSE.txt"; cp "$S/Theorafile/licenses/LICENSE" "$kit/licenses/Theorafile-LICENSE.txt"
for n in libogg libvorbis libtheora; do cp "$S/Theorafile/licenses/$n.LICENSE" "$kit/licenses/$n-LICENSE.txt"; done
cp "$GC/README.QUICK" "$kit/licenses/boehm-gc-README.QUICK.txt"; cp "$VITASDK/arm-vita-eabi/share/licenses/SDL2/LICENSE.txt" "$kit/licenses/SDL2-LICENSE.txt"
# No debug sections in the published objects and libraries: they would carry this machine's build paths.
find "$kit" \( -name '*.a' -o -name '*.o' \) -print0 | xargs -0 -n 20 "$VITASDK/bin/arm-vita-eabi-strip" --strip-debug

# Sources archive: every library at its commit (pristine) + the boehm copy + our patch scripts and our own sources.
src=$w/sources; mkdir -p "$src/third_party" "$src/tools"
for n in vitaGL FAudio Theorafile FNA3D; do cp -r "$S/$n" "$src/third_party/$n"; done; cp -r "$GC" "$src/third_party/bdwgc"
cp "$root/tools/patch_vitagl.py" "$root/tools/patch_fna3d.py" "$root/tools/build_vita_libs.sh" "$root/tools/release_kit.sh" "$root/tools/build_from_kit.sh" "$root/tools/link_vita.py" "$src/tools/"
cp -r "$root/src/runtime" "$src/runtime"; mkdir -p "$src/vita"; cp "$root/src/vita"/{main.cpp,audio_cache.cpp,audio_cache.h,gl_bridge.c,gl_bridge.h,palette.h,timing.cpp,timing.h} "$src/vita/"
cat > "$src/README-sources.txt" <<EOF
Sources of the libraries linked into the Owlboy Vita port, each at the commit named in manifest.txt, unmodified. Our changes to them
are the scripts tools/patch_vitagl.py (vitaGL, LGPL-3.0) and tools/patch_fna3d.py (FNA3D); apply them to a copy with
"python3 -I tools/patch_vitagl.py <dir>". The build commands are in tools/release_kit.sh. vitaGL is LGPL-3.0: the kit holds its
object code as a static library libvitaGL.a; the sources above and the build script let you rebuild and relink it.
EOF
t="tar --sort=name --owner=0 --group=0 --numeric-owner --mtime=@0 -cf -"
export XZ_OPT="-6 -T$J"
(cd "$src" && $t . | xz -c) > "$rel/owlboy-vita-sources.tar.xz.tmp"

# Manifest
python3 -I - "$kit" "$src" "$rel" "$VITASDK" <<'PY'
import hashlib, os, sys
kit, src, rel, sdk = sys.argv[1:]
def sha(p):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for b in iter(lambda: f.read(1 << 20), b''): h.update(b)
    return h.hexdigest()
comp = [('vitaGL', '0346b5fb3c2dbaef4cc8ab55073a4bf8dbdd2c9c', 'LGPL-3.0', 'patched by tools/patch_vitagl.py'),
        ('FNA3D', '86e6472a909664747c033f94575da96fd97a6a48', 'zlib', 'patched by tools/patch_fna3d.py; includes MojoShader (zlib)'),
        ('FAudio', 'fc207d37223bc93d8e00e0db6f679b289d08e8e3', 'zlib', 'unpatched'),
        ('Theorafile', '70fef0f8f38727da61039a23c7003f481f583e1c', 'zlib (bundled libogg, libvorbis, libtheora: BSD-3-Clause)', 'unpatched'),
        ('Boehm GC (bdwgc 8.2.8, copy in ladxhd-vita dd9811d5a3c8c81b55fffa32214dd04af8daf005)', '-', 'Boehm-Demers-Weiser permissive licence (see BDWGC-README.md)', 'gc.o'),
        ('VitaSDK packages in sysroot (zlib, libpng, freetype, bzip2, vitashark, SceShaccCgExt, taihen, math-neon)', 'unpacked from the VitaSDK package repository', 'each package keeps its own licence (zlib, libpng, FTL/GPL-2.0, bzip2, MIT)', 'headers and static libraries'),
        ('Owlboy Vita runtime and host (src/runtime, src/vita)', 'this repository', 'GPL-3.0', 'compiled into obj/')]
with open(rel + '/manifest.txt', 'w') as m:
    m.write('Owlboy Vita kit manifest. The kit holds nothing derived from the game.\nVitaSDK libSDL2.a sha256 %s\n\n[components] name | version/commit | licence | note\n' % (sha(sdk + '/arm-vita-eabi/lib/libSDL2.a')))
    for c in comp: m.write(' | '.join(c) + '\n')
    for title, d in (('kit', kit), ('sources', src)):
        m.write('\n[%s files] sha256  bytes  path\n' % title)
        for r, _, fs in sorted(os.walk(d)):
            for f in sorted(fs):
                p = os.path.join(r, f); m.write('%s  %d  %s\n' % (sha(p), os.path.getsize(p), os.path.relpath(p, d)))
PY
echo "Source commit of this repository: $commit" >> "$rel/manifest.txt"
cp "$rel/manifest.txt" "$kit/MANIFEST.txt"
check_private "$kit" "$src" "$rel/manifest.txt"
(cd "$kit" && $t . | xz -c) > "$rel/owlboy-vita-kit.tar.xz.tmp"
check_private "$rel/owlboy-vita-kit.tar.xz.tmp" "$rel/owlboy-vita-sources.tar.xz.tmp"
mv "$rel/owlboy-vita-kit.tar.xz.tmp" "$rel/owlboy-vita-kit.tar.xz"; mv "$rel/owlboy-vita-sources.tar.xz.tmp" "$rel/owlboy-vita-sources.tar.xz"
pctools
ls -l "$rel"/*.tar.xz "$rel/manifest.txt"; sha256sum "$rel"/*.tar.xz | cut -c1-16

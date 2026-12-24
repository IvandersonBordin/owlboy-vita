#!/bin/bash
# PC only: translate the decompiled copy (build/decomp, never publish) to C++ in build/gen/src.
set -e -o pipefail; R=$(cd "$(dirname "$0")/.." && pwd); B=$R/build; cd "$B"
export DOTNET_ROOT=$B/dotnet10 DOTNET_CLI_HOME=$B/dotnet-home NUGET_PACKAGES=$B/nuget DOTNET_CLI_TELEMETRY_OPTOUT=1 DOTNET_NOLOGO=1 PATCH_DIR=$R/src/port/edits
dotnet10/dotnet build "$R/src/cs2cpp" -c Release -o "$B/cs2cpp-out" 2>&1 | grep -E "error|Erro\(s\)" | sort -u | head -20 || true
S="$B/game $B/decomp/Owlboy $B/decomp/GamedevUtility $B/decomp/TimSort $B/decomp/FNA"; T="dotnet10/dotnet cs2cpp-out/Cs2Cpp.dll"; mkdir -p portinc gen/new
$T stubs "$B/portinc/stubs.h" "$R/src/runtime/include/rt" $S
rm -rf gen/new; mkdir -p gen/new gen/src; $T gen "$B/gen/new" "$R/src/port" $S | grep -v "^C# "
# keep timestamps of unchanged files so that only changed ones are rebuilt
for f in gen/new/*; do cmp -s "$f" "gen/src/$(basename "$f")" || cp "$f" gen/src/; done
for f in gen/src/*; do [ -e "gen/new/$(basename "$f")" ] || rm "$f"; done

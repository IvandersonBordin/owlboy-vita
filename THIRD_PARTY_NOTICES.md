# Third-party notices — Owlboy Vita

This project's own code is licensed under GPL version 3 (see `LICENSE`). It builds on the work below; each keeps its own licence.

## Code this project starts from

- **ladxhd-vita**, Maximilian Vogt, MIT licence (`src/LICENSE.ladxhd-vita`). The C# to C++ translator (`src/cs2cpp`) and the runtime
  (`src/runtime`) start from it. Local changes are recorded in the history of this repository.

## Libraries in the prebuilt kit (built from the pinned sources in `owlboy-vita-sources.tar.xz`, with our patch scripts)

- **vitaGL**, Rinnegatamante, LGPL version 3. Patched by `tools/patch_vitagl.py`. The exact source and the patch are in the sources archive,
  so the library can be rebuilt and replaced.
- **FNA3D** and **MojoShader**, Ethan Lee and contributors (MojoShader: Ryan C. Gordon), zlib licence. Patched by `tools/patch_fna3d.py`.
- **FAudio**, Ethan Lee, Luigi Auriemma and the MonoGame Team, zlib licence.
- **Theorafile**, Ethan Lee, zlib licence, with libogg, libvorbis and libtheora by the Xiph.Org Foundation, BSD licence.
- **Boehm-Demers-Weiser garbage collector** (bdwgc), MIT-style licence.
- VitaSDK packages linked into the program: **zlib** (zlib licence), **libpng** (libpng licence), **bzip2** (bzip2 licence),
  **FreeType** (FreeType licence), **math-neon** (MIT), **vitaShaRK** (Rinnegatamante, LGPL version 3), and the VitaSDK import stubs for taiHEN and SceShaccCg (VitaSDK project).
  FreeType: portions of this software are copyright (c) The FreeType Project (www.freetype.org). All rights reserved.
  The licence texts are in `licenses/` (and in the `licenses/` folder of the kit and pctools archives).

## Scripts from the vita-port skill

- `.agents/skills/vita-port/scripts/check_vpk.py` and `make_placeholder_assets.py` come from the **vita-port** skill by yannis100, MIT licence.

## Our modifications to these libraries

FNA3D/MojoShader and vitaGL are used with local modifications made by this project (`tools/patch_fna3d.py`, `tools/patch_vitagl.py`).
These altered versions are not the original software and are not maintained by their authors. The modifications were written with the help
of AI, so they are kept in this project and are never offered to the upstream projects (FNA, FNA3D, FAudio and Theorafile do not accept
AI-generated contributions). Please report problems with this port here, not to the authors of the libraries it uses.

## Downloaded by the builder on the player's computer (not redistributed here)

- **VitaSDK** toolchain and **SDL2** (zlib licence), from the VitaSDK autobuilds and packages.
- **.NET runtime**, Microsoft, MIT licence. **Ninja**, Apache 2.0 licence.
- For the Windows edition of the game only, the reference libraries its program has merged in or leaves out: the **Mono** class libraries
  (MIT licence) from **MonoKickstart** (Ethan Lee), **SharpFont** (Robert Rouhani, MIT licence), **K4os.Compression.LZ4** (Milosz Krajewski,
  MIT licence) and **System.Memory** (.NET Foundation, MIT licence) from NuGet. They are read by the decompiler only; nothing of them goes
  into the Vita program.

## PC tools of this project and what they use

- **ICSharpCode.Decompiler** (ILSpy), MIT licence, used by `src/decomp` on the player's own copy of the game.
- **Roslyn** (Microsoft.CodeAnalysis), MIT licence, used by `src/cs2cpp`.
- **K4os.Compression.LZ4**, Milosz Krajewski, MIT licence, used by `src/pack`.
- **PyInstaller** bootloader (GPL version 2 with an exception for bundled programs), used to package the builder.
- **Python** (PSF licence) and **Tcl/Tk** (BSD-style licence), packaged inside the builder program.

## The game

*Owlboy* and its trademarks belong to D-Pad Studio. This project does not include, and never publishes, the game's executable, its data, or
anything derived from them: the decompiled C#, the generated C++ and the Vita program are made on each player's computer from their own copy.
**FNA** (Ethan Lee, Microsoft Public License) ships with the game; it is translated together with the game on the player's computer.

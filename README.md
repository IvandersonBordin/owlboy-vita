<h1 align="center">Owlboy for PlayStation Vita</h1>

<p align="center">
  <img src="docs/media/cover.png" alt="Owlboy title screen running on the port" width="720">
</p>

<p align="center">
  <a href="../../releases/latest"><img alt="Latest release" src="https://img.shields.io/github/v/release/IvandersonBordin/owlboy-vita?include_prereleases&label=download&color=6a5acd"></a>
  <img alt="Platform" src="https://img.shields.io/badge/platform-PS%20Vita-003791">
  <img alt="Status" src="https://img.shields.io/badge/status-beta-orange">
  <a href="LICENSE"><img alt="License" src="https://img.shields.io/badge/license-GPL--3.0-blue"></a>
</p>

<p align="center">
  <b>An unofficial native port of <i>Owlboy</i> to the PS Vita.</b><br>
  The game's C# code is translated to C++ and compiled for the console: no emulator.<br>
  <a href="GUIA-PT.md">🇧🇷 Guia em português</a>
</p>

> [!NOTE]
> **Beta.** It runs at 60 FPS in most scenes and has been played on a real PS Vita across many areas, but the whole game has not been
> tested to the end yet. If something goes wrong on your console, please [report it](#-reporting-bugs) (English or Portuguese).

<p align="center">
  <img src="docs/media/vita-cliffs.png" alt="Flying between cliffs on a PS Vita" width="49%">
  <img src="docs/media/vita-sky.png" alt="A sky island at dusk on a PS Vita" width="49%">
</p>
<p align="center"><sub>Screenshots taken on a real PS Vita. The green number in the corner is the frame counter of a console plugin, not part of the game.</sub></p>

## 🚀 Quick start

You need **your own copy of Owlboy from Steam** and a PS Vita with **HENkaku/Ensō**, VitaShell and **libshacccg.suprx** extracted.
Nothing from the game is distributed here: you build the Vita version yourself, on your computer, with one click.

### Before you start

- **Game files.** The builder accepts the **Steam** edition of Owlboy, both the **Linux** and the **Windows** files (either one works on
  either computer; the Windows files give the same program). If your files are different, it stops at the first step and shows which
  files differ; nothing is built. The **GOG** edition has **not been verified yet**: it may be refused. Reports are welcome.
- **Memory card space.** About **0.6 GB** on the Vita: the game data folder is about 510 MB and the installed `owlboy.vpk` is about 22 MB.
  The VPK file itself can be deleted after installing. On the computer you need about 4 GB free while building.
- **libshacccg.suprx** is Sony's shader compiler, which we cannot distribute. Many homebrew games need it, so you may already have it in
  `ur0:data/libshacccg.suprx`. If not, the PS Vita homebrew guides at [vita.hacks.guide](https://vita.hacks.guide) explain how to extract it
  from your own console.
- **Clock plugins.** The game sets its own clocks (CPU 444 MHz, GPU 166 MHz). Overclocking plugins can override them and may crash the game;
  if you see crashes, turn them off for Owlboy.

### 1. Build the Vita version

Download the builder for your computer from the **[latest release](../../releases/latest)**:

| Your computer | Download | Then |
| --- | --- | --- |
| 🪟 **Windows** 10/11 (64-bit) | `OwlboyVitaBuilder-WINDOWS.zip` | extract it and double-click `OwlboyVitaBuilder.exe` |
| 🐧 **Linux** (64-bit) | `OwlboyVitaBuilder-LINUX.tar.gz` | extract it and double-click (or run) `OwlboyVitaBuilder` |

A window opens in Portuguese or English with three steps: **choose your Owlboy folder**, choose where to save the result, and click
**Build my Vita game**.

> [!TIP]
> Windows may say it "protected your PC" because the program is not code-signed: click **More info**, then **Run anyway**.
> The first build takes 20 to 60 minutes, downloads about 140 MB of free tools and needs about 4 GB of free disk space.

### 2. Install on the Vita

When the builder says it is done, it opens a folder with two things:

1. **`owlboy.vpk`**: copy it to the Vita and install it with VitaShell (open the file, press ✕).
2. **`owlboy/`**: copy the whole folder to `ux0:data/`.

Open the **Owlboy** bubble on the LiveArea and play. These files contain your copy of the game: please do not share them.

**Saves.** They are in `ux0:data/owlboy/user`, never in the files the builder makes. To update to a newer version, install the new
`owlboy.vpk` and copy the new `owlboy/` folder over the old one, choosing "replace": the `user` folder (your saves) is kept. Do **not**
delete the old `owlboy/` folder first. A backup copy of `user` is a good idea before any update.

## 🎮 Controls

The port uses the game's own PlayStation layout. The Vita has no L2/R2 or L1/R1, so:

| Vita | Takes the place of |
| --- | --- |
| L / R | L2 / R2 |
| Touch the left / right half of the screen | L1 / R1 |

The button hints in the game were redrawn pixel by pixel in the original style for the Vita.

## 📊 Status

| Area | State |
| --- | --- |
| Graphics | ✅ Drawn at the game's 2x scale and smoothly scaled to the 960x544 screen, like the PC version |
| Speed | ✅ 60 FPS in most scenes, including water, fog and night |
| Loading | ✅ 1 to 4 seconds when changing areas |
| Sound | ✅ Working |
| Saving | ✅ Working |
| Whole game | 🟡 Not played to the end on the console yet |

### Known issues (we are still working on these)

- **Lava area: about 45 FPS.** The lava area of the second dungeon runs at about 45 FPS instead of 60. The heat-shimmer effect over the
  lava is what costs the most on the Vita's graphics chip. We kept it so the game looks like the original, and we are still looking for a
  way to make it faster. Everything else we measured runs at 60 FPS; a few very busy moments can dip a little.
- **The console may turn off (GPU crash).** In testing, the Vita sometimes shut down by itself with a graphics error. All of those came at a
  higher graphics clock; the game now uses a lower one (166 MHz) and has not crashed at it in our tests so far, but those tests were short.
  Long sessions are still being tested. **Save often.** It may also be a problem of our test console only: it has only been seen on the one
  PS Vita we test on, and that same console has had graphics crashes in official games too. If it happens on yours, please report it.
- **Memory in very long sessions.** Before the fixes, one very long session ran out of memory. It has not happened since, but we have not yet
  confirmed it over many hours of play. If the game closes after a long time, please send the log.
- **Short pauses.** Moving to a new area takes 2-3 seconds and gets a little slower the longer you play; right after it, there can be a
  short hitch (about 0.2 s). Opening the pause menu many times in a row can also hitch briefly.
- **A rare game error closes the game** instead of showing a message. The log (`log.txt`) then holds what happened; please send it.
- **Not played to the end yet.** Many areas were tested on a real Vita, but not the whole game; the later areas are the least tested.
- Only the PS Vita (handheld) has been tested, not the PS TV. The **GOG** edition of the game has not been verified with the builder.
- **Overclock plugins** (for example VitaGrafix or clock changers) can override the game's clocks and make crashes more likely: turn them
  off for Owlboy.

## ⚙️ How it works

1. The builder decompiles the game's C# from your own copy (`src/decomp`).
2. A translator converts it to C++ (`src/cs2cpp`), with a few small source edits for the Vita (`src/port/edits`, which hold no game code).
3. A runtime library supplies what the game expects from .NET (`src/runtime`), and the host layer talks to the Vita (`src/vita`).
4. Everything is compiled for the Vita's ARM processor with VitaSDK, with graphics through FNA3D and vitaGL and sound through FAudio.

## 🐞 Reporting bugs

If the game crashes, freezes, sounds wrong, or something does not behave like the original, or the builder fails on your computer, please
tell us. Every report helps make the port better for everyone.

**1. Create a GitHub account** (free): [github.com/signup](https://github.com/signup). You only need to do this once.

**2. Get the game's log from the Vita** (if the problem was in the game):
1. Open **VitaShell** on the Vita.
2. Press **SELECT** to start FTP (it shows an address like `ftp://192.168.x.x:1337`), or plug in the USB cable and choose **USB** in VitaShell's menu.
3. On the computer, go to `ux0:/data/owlboy/` and copy **`log.txt`** (the last session) and **`log-old.txt`** (the session before).
   If the game closed by itself, copy the logs before starting the game again.
4. If you can, take a screenshot when the problem shows (**PS + Start**; they are in the Vita's Photos app).

**3. If the builder failed:** on its error screen, click **"Open the logs"** and take the file of the step that failed. Before attaching it,
open it in a text editor and replace your **user name** and personal folder names with `XXX` if you do not want them public. The
**"Report a problem"** button on the same screen opens the report page.

**4. Open the report:** go to **[Report a bug](../../issues/new/choose)**, choose **"Bug report / Relatar um erro"** and fill it in: what
happened, where (area of the game or builder step), what you were doing and whether it always happens. Drag the files and screenshots
into the text box to attach them. English or Portuguese are both fine.

**Before sending**, check the [issues](../../issues) list in case someone already reported the same problem; if so, add what you saw there.
Never put passwords, e-mail addresses or other personal data in a report: everything there is public.

We read every report and fix what we can as soon as possible.

## 🛠️ For developers

<details>
<summary><b>Builder details and command line</b></summary>

The builder checks that your Owlboy folder is one of the supported Steam editions, Linux or Windows (by SHA-256 of `Owlboy.exe`, `FNA.dll`,
the texture packs and, per edition, `GamedevUtility.dll` and `TimSort.dll` or `Steamworks.NET.dll` and `GalaxyCSharp.dll`). For the
Windows files it also downloads, checked by SHA-256, the Mono class libraries that the Linux files ship (from MonoKickstart) and three
NuGet libraries: the decompiler and the translator only read their metadata. It downloads a pinned [VitaSDK](https://vitasdk.org) with SDL2, a .NET runtime and Ninja, checked by
SHA-256, plus this project's prebuilt kit (the Vita libraries and our PC tools, all built from source by the release workflow). Then it
decompiles your copy, translates it to C++, compiles it for the Vita and prepares the data folder. Everything happens on your computer.

Command line, without the window, on Linux and Windows (Python 3.9+):

```sh
python3 builder/build.py --game "/path/to/Owlboy" --out DIR [--cache DIR] [--jobs N]
```

It writes `DIR/owlboy.vpk` and `DIR/owlboy/`.

The two downloads are produced by the GitHub Actions workflow [`builder.yml`](.github/workflows/builder.yml) (PyInstaller) when a version
tag is pushed. They contain only this repository's code (GPL-3.0), never the game or anything derived from it.

</details>

<details>
<summary><b>What is in this repository</b></summary>

| Folder | What it is |
| --- | --- |
| `builder/` | The builder: window, command line and build pipeline |
| `src/decomp/` | Decompiler front end (ICSharpCode.Decompiler) |
| `src/cs2cpp/` | The C# to C++ translator (Roslyn) |
| `src/port/edits/` | Small source edits for the Vita, located by hash: they hold no game code |
| `src/runtime/` | The runtime library that supplies what the game expects from .NET |
| `src/vita/` | The PS Vita host: start-up, graphics bridge to vitaGL, audio cache, timing |
| `src/pack/` | Prepacks the game's textures into palette images for the Vita's GPU |
| `tools/` | Kit and library build scripts, the patches applied to FNA3D and vitaGL, and `check_no_game_text.py` |

The decompiled C#, the generated C++ and every binary built from them are derived from the commercial game: keep them local and never
redistribute them.

</details>

## 🤖 How this port is made

This project is built with the help of AI. The code is written with an AI coding assistant ([Claude Code](https://claude.com/claude-code)
by Anthropic). Ivanderson Bordin directs the work, decides what to build and tests every build on a real PS Vita.

## 🙏 Credits

- **[D-Pad Studio](https://www.dpadstudio.com)** for *Owlboy*. If you like the game, please support them by buying it.
- **ladxhd-vita** by Maximilian Vogt: the translator and the runtime start from it.
- **[vitaGL](https://github.com/Rinnegatamante/vitaGL)** and **vitaShaRK** by Rinnegatamante.
- **[FNA](https://fna-xna.github.io)**, **FNA3D**, **FAudio** and **Theorafile** by Ethan Lee and contributors.
- **MojoShader** by Ryan C. Gordon, and **MonoKickstart** by Ethan Lee.
- **[VitaSDK](https://vitasdk.org)**, **SDL2**, **HENkaku**, **Ensō**, **VitaShell** and the PS Vita homebrew community.
- The **Boehm-Demers-Weiser** garbage collector, **ILSpy** (ICSharpCode.Decompiler), **Roslyn** and **.NET**, **Mono**, **SharpFont**,
  **K4os.Compression.LZ4**, the **Xiph.Org** codecs, **FreeType**, **Python**, **PyInstaller** and **Ninja**.
- The **vita-port** skill by yannis100.
- The full list, with licences, is in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## 📜 Licence

The code of this project is licensed under the GNU GPL version 3 (see [LICENSE](LICENSE)). *Owlboy* and its trademarks belong to their
owners. This project is unofficial and non-commercial, and is not affiliated with or endorsed by D-Pad Studio. No game files are included.

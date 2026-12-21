<h1 align="center">Owlboy for PlayStation Vita</h1>

<p align="center">
  <img src="docs/media/cover.png" alt="Owlboy title screen running on the port" width="720">
</p>

<p align="center">
  <img alt="Platform" src="https://img.shields.io/badge/platform-PS%20Vita-003791">
  <img alt="Status" src="https://img.shields.io/badge/status-in%20development-orange">
  <img alt="Download" src="https://img.shields.io/badge/download-not%20available%20yet-lightgrey">
</p>

<p align="center">
  <b>An unofficial native port of <i>Owlboy</i> to the PS Vita.</b><br>
  The game's C# code is translated to C++ and compiled for the console: no emulator.<br>
  <a href="LEIA-ME-PT.md">🇧🇷 Leia em português</a>
</p>

> [!IMPORTANT]
> **There is nothing to download yet.** This page only presents the project. The source code is private for now, and there is no release date.

<p align="center">
  <img src="docs/media/jungle.png" alt="A jungle level" width="49%">
  <img src="docs/media/temple.png" alt="The owl temple" width="49%">
</p>
<p align="center"><sub>Captured from the translated version running on a PC, the same code that is compiled for the Vita.</sub></p>

<p align="center">
  <img src="docs/media/vita-cliffs.png" alt="Flying between cliffs on a PS Vita, with L and R button hints" width="49%">
  <img src="docs/media/vita-sky.png" alt="A sky island at dusk on a PS Vita" width="49%">
</p>
<p align="center"><sub>Screenshots taken on a real PS Vita. The green number in the corner is the frame counter of a console plugin, not part of the game.</sub></p>

## 📊 Status

It runs on a real PS Vita and has been played for sessions of 10 to 15 minutes across several areas: the village, houses, the owl temple, caves, sky islands and night scenes.

| Area | State |
| --- | --- |
| Title screen and menus | ✅ Working |
| Graphics | ✅ Drawn at the game's own 2x scale and smoothly scaled to the Vita's 960x544 screen, so it looks like the PC version |
| Speed | 🟡 60 FPS in most scenes; 31 to 50 FPS with heavy effects (waterfalls, fog, night). Being optimised |
| Loading | ✅ 1 to 4 seconds when changing areas (it used to take up to 10) |
| Sound | ✅ Works; the sound files are read through a memory cache, with no late audio in the latest logs |
| Controls | ✅ Mapped to the Vita, with the game's button hints redrawn in the Vita's style |
| Stability | 🟡 After many area changes the game can run out of memory and close; the cause is being fixed |
| Saving | ⚪ Not tested on the console yet |

## 🎮 Controls

The port uses the game's own PlayStation layout. The Vita has no L2/R2 or L1/R1, so:

| Vita | Takes the place of |
| --- | --- |
| L / R | L2 / R2 |
| Touch the left / right half of the screen | L1 / R1 |

The button hints in the game were redrawn pixel by pixel in the original style: **L** and **R** keys, a small touch screen for the touch actions, and **START** / **SELECT**.

## ⚙️ How it works

*Owlboy* is written in C# and normally runs on a .NET runtime, which is heavy for the Vita. This port translates the code ahead of time:

1. A translator converts the game's C# code to C++.
2. A small runtime library supplies what the game expects from .NET.
3. The result is compiled for the Vita's ARM processor, with graphics through vitaGL and sound through FAudio.

On a PC, the translated version needs about 1.8 times fewer processor cycles than the original.

## ❓ Questions

**Will I need to own the game?** Yes. Nothing from the game is distributed here, and any future version will require your own copy.

**When will it be released?** There is no date. The whole game has to be tested on the console first.

**Can I see or use the code?** Not yet.

## 🤖 How this port is made

This project is built with the help of AI. The code is written with an AI coding assistant ([Claude Code](https://claude.com/claude-code) by Anthropic). Ivanderson Bordin directs the work, decides what to build and tests the builds on a real PS Vita.

## 🙏 Credits

- **[D-Pad Studio](https://www.dpadstudio.com)** for *Owlboy*. If you like the game, please support them by buying it.
- **ladxhd-vita**, by Maximilian Vogt, the project the translator and runtime are derived from.
- **[FNA](https://fna-xna.github.io)**, **[vitaGL](https://github.com/Rinnegatamante/vitaGL)**, **[VitaSDK](https://vitasdk.org)** and the PS Vita homebrew community.

## 📜 Rights

The text of this page is © 2026 Ivanderson Bordin, all rights reserved. No licence to copy, modify or redistribute it is granted.

*Owlboy* and its trademarks belong to their owners. This project is unofficial and non-commercial, and is not affiliated with or endorsed by D-Pad Studio. The screenshots, including the cover, show the game's own artwork and logo, which belong to D-Pad Studio.

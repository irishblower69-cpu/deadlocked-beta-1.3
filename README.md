# Deadlocked Beta 1.3

An early, unofficial Windows build of *Ratchet: Deadlocked* (NTSC-U), made with [OpenRAC](https://github.com/OpenRAC/OpenRAC).

**This repository is the source of Beta 1.3. You build it on your own PC with the program and levels of your own disc.**

| Works in Beta 1.3 | Does not yet |
|---|---|
| Startup, and the main menu with its arena background | Not tested yet: playing a level through, multiplayer, sound and movies |
| All 12 campaign levels load and draw, with characters, at about 60 frames a second | The prompts on screen show controller buttons, also on a keyboard |

On December 25, 2026 each level was run for 3,000 frames without a crash, about half of them after the player gets control.
Saving, loading and the keyboard menus worked in Beta 1.2 and were not tested again in this build.

New since 1.2: the decompiled C is now complete. Every function of the North American version has C that gives the disc's exact
bytes. Where the PC build cannot run that C yet (mostly vector-unit assembly), it still runs the disc's own instructions,
translated from your copy while it builds.

## You need

- Windows 10 or 11 (64-bit) and a graphics card with OpenGL 4.1
- about 15 GB of free space, and Python 3.11 or newer for the disc setup
- an image of **your own** disc: Ratchet: Deadlocked, North America, SCUS-97465

No disc files are included.

## What is here, and building it

| Folder or file | What it is |
|---|---|
| `OpenRAC-merged/` | the engine: OpenRAC with our changes merged in |
| `decomp-ours/` | our decompiled C, prepared for the engine (`config`, `include`, `src`, `tools`) |
| `build-ours.sh`, `nb.sh` | configure and build; continue a build |
| `prepare-ours.py`, `plain-prototypes.py`, `fit-c.py`, `fit-signatures.py` | make `decomp-ours` from the decompilation |
| `play-merged.sh`, `sweep-merged.sh` | hidden test runs of one or more levels |

The build needs Visual Studio with C++, LLVM/Clang, Python and Git Bash, and the program and levels of your own disc in
`decomp-ours/baserom`: `OpenRAC-merged/port/README.md` says how to get them. The other games' decompilations, which OpenRAC
keeps as submodules, are not included.

## Source and licenses

OpenRAC is under the GNU GPL v3 or later. The decompilation is
[OpenRAC/rac4-decomp](https://git.openrac.dev/OpenRAC/rac4-decomp) and its contributors' work, with matches added here.

Ratchet & Clank is a trademark of Sony Interactive Entertainment, and the games were developed by Insomniac Games.
This is a fan project, not affiliated with or endorsed by either.

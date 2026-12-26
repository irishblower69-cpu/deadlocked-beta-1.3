# Deadlocked Beta 1.31

An early, unofficial Windows build of *Ratchet: Deadlocked* (NTSC-U), made with [OpenRAC](https://github.com/OpenRAC/OpenRAC).

**This repository is the source of Beta 1.31. You build it on your own PC with the program and levels of your own disc.**

| Works in Beta 1.31 | Does not yet |
|---|---|
| Startup, and the main menu with its arena background | Not tested yet: playing a level through, multiplayer, sound and movies |
| All 12 campaign levels load and draw, with characters, at about 60 frames a second | The prompts on screen show controller buttons, also on a keyboard |

On December 25, 2026 each level was run for 3,000 frames without a crash, about half of them after the player gets control.
Saving, loading and the keyboard menus worked in Beta 1.2 and were not tested again in this build.

New since 1.2: the decompiled C is now complete. Every function of the North American version has C that gives the disc's exact
bytes. Where the PC build cannot run that C yet (mostly vector-unit assembly), it still runs the disc's own instructions,
translated from your copy while it builds.

New in 1.31 (December 26, 2026):

- Fixed: vehicles did no damage, health pickups did not heal, and health orbs in Catacrom Four could not be destroyed.
  Several other calls to the wrong copy of a function were put right.
- Fixed: squadmates' random combat lines were never picked. The picks were tested; the lines have not been listened to in a game.
- Press ~ for the menu. Its Mods tab switches the code mods on and off while you play; `mods/README.txt` has the rest.
- The play scanner, one of those mods, writes down which functions run while you play. When you close the game a report opens with
  the log's errors, slow moments, and leads for what functions do. It writes text only and keeps at most 200 MB.
- `Play Deadlocked.cmd` backs up your saves each time.

## You need

- Windows 10 or 11 (64-bit) and a graphics card with OpenGL 4.1
- about 25 GB of free space
- an image of **your own** disc: Ratchet: Deadlocked, North America, SCUS-97465
- [Python](https://www.python.org/downloads/) 3.11 or newer, with "Add python.exe to PATH" ticked
- [Git](https://git-scm.com/downloads/win)
- [Visual Studio](https://visualstudio.microsoft.com/downloads/) (Community is free) with "Desktop development with C++"
- [LLVM](https://github.com/llvm/llvm-project/releases) (Clang), the `win64.exe` installer

No disc files are included.

## Build and play

1. Get the source into a folder with a short path, such as `C:\deadlocked`:
   `git clone https://github.com/irishblower69-cpu/deadlocked-beta-1.3 C:\deadlocked`
2. Drop your `.iso` on `Set up my disc.cmd` and wait for "Done".
3. Run `Build.cmd` and wait for "Done". It downloads the open-source libraries it needs. The first build is long: 27 minutes on
   our PC (16 threads), after about 5 minutes for the disc.
4. Run `Play Deadlocked.cmd`.

Warnings that `games/rac1`, `rac2` or `rac3` "could not be checked out" are normal: the other games are not part of this repository.

If the build stops, its last lines say why. A missing tool is named there; after a fix, run `Build.cmd` again and it carries on.

The folders `data`, `decomp-ours\baserom`, `OpenRAC-merged\assets` and `OpenRAC-merged\port\build` hold game data from your disc once
you have done this. Do not share or upload them.

## What is here

| Folder or file | What it is |
|---|---|
| `Set up my disc.cmd`, `setup_disc.py` | take what the build and the game need from your disc image |
| `Build.cmd`, `Play Deadlocked.cmd` | build the game; play it |
| `OpenRAC-merged/` | the engine: OpenRAC with our changes merged in |
| `decomp-ours/` | our decompiled C, prepared for the engine (`config`, `include`, `src`, `tools`) |
| `mods/`, `mods_src/`, `Build code mods.cmd`, `Add a mod.cmd` | code mods with their source, and your own mods |
| `scan-report.py`, `Scan report.cmd` | the play scanner's report |
| `build-ours.sh`, `nb.sh` | the same build from Git Bash; list all of a build's errors |
| `prepare-ours.py`, `plain-prototypes.py`, `fit-c.py`, `fit-signatures.py` | make `decomp-ours` from the decompilation (developers) |
| `play-merged.sh`, `sweep-merged.sh` | hidden test runs of one or more levels (developers) |

The other games' decompilations, which OpenRAC keeps as submodules, are not included.

## Source and licenses

OpenRAC is under the GNU GPL v3 or later. The decompilation is
[OpenRAC/rac4-decomp](https://git.openrac.dev/OpenRAC/rac4-decomp) and its contributors' work, with matches added here.

Ratchet & Clank is a trademark of Sony Interactive Entertainment, and the games were developed by Insomniac Games.
This is a fan project, not affiliated with or endorsed by either.

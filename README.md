# Deadlocked v1.42

An early, unofficial Windows build of *Ratchet: Deadlocked* (NTSC-U).

**This repository is the source of v1.42. You build it on your own PC with the program and levels of your own disc.**

| Works in v1.42 | Does not yet |
|---|---|
| Startup, and the main menu with its arena background | Not fully tested yet: the last fight with Shellshock and what follows, sound and movies |
| Online matches for up to 8 players, all 5 modes ([guide](MULTIPLAYER.md)) | Online matches between different PCs are not tested yet |
| All 12 campaign levels load and draw, with characters, at about 60 frames a second | The prompts on screen show controller buttons, also on a keyboard |

On December 28, 2026 a test player ran all 12 campaign levels and their co-op copies for 5 minutes each, with a texture pack and without, moving, aiming and firing,
without a crash. On December 29 all 12 campaign levels ran again with the online multiplayer in the build, about 50 seconds each, without a crash or an error.
People have played the campaign and co-op up to the last fight with Shellshock.

**How to use it:** [all fixes](#all-fixes-december-24-to-29-2026) · [build and play](#build-and-play) · [online matches for 8 players](#multiplayer-guide) ·
[online co-op](#play-co-op-online) · [take out, change and pack models, pictures and sounds](#the-asset-extractor-and-mod-packer)

**New in v1.42: online multiplayer (December 29, 2026)**

- Matches for up to 8 players in Conquest, Capture the Flag, Deathmatch, King of the Hill and Juggernaut, on the 11 multiplayer maps.
- A lobby in the game's own red and grey: find or create a game, a room with teams, skins and ready, chat, friends, stats and results.
- The lobby's server is included (`lobby-server`), so anybody can run a lobby. Players never see each other's address.
- Tested with hidden copies of the game on one PC: two players on every map, eight players once in each mode, and a slow connection.
  If a guest or the host quits, the others play on.
- If your connection drops during a match, the game asks for your place back by itself for two minutes. Tested with a 12-second cut.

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
- Online co-op for two players, each with a full screen of their own: see "Play co-op online".
- GAME SETTINGS has PC SETTINGS (resolution, vsync, picture, controls, mods), the same menu as the ~ key.
- The MULTIPLAYER menu no longer stays black, and a local match starts.
- GAME SETTINGS has ENHANCED GRAPHICS (modern shadows and ambient occlusion). Turning it on starts the game again with
  Vulkan, on the graphics card with the most memory; turning it off is instant. It takes the place of SOUND (stereo or mono).
- ENHANCED GRAPHICS has bounced light and reflections as well, once the levels' lighting is prepared from your own disc:
  `Build everything.cmd` does it after the game (about 10 minutes on 16 threads, 1.2 GB in `data/probes`). Without it the game draws
  its original lighting. The first time it downloads Embree 4.4.1 (71 MB).
- SHADOW QUALITY High (GAME SETTINGS, ENHANCED GRAPHICS on) works out light and shadow for every pixel instead of every 4x4 block,
  from maps with four times the detail: smooth edges, sharp where a thing stands and softer further from it. Each level's bounced
  light is set so that the picture is about as bright as the original's. The first start after an update takes about half a minute
  longer, once, while the graphics card's programs are made.
- A PCSX2 texture pack in `mods/enhanced-textures` has its own switch, "Enhanced textures", in the Mods tab: it works while you play, with a pause of about 2 seconds. No pack is included.

The next part lists every fix since December 24; `BUG-FIXES.txt` has the causes, and what was tested.

New on December 27, 2026 (press ~ for the menu):

- **Surface detail** and an **Ultra** preset (Enhanced tab): relief and shine on walls, floors, armor and enemies, worked out from
  the game's own textures.
- **PCSX2 saves**: Storage tab, "Load a PCSX2 save file" (`.ps2`, `.psu` or a folder card, American saves). Your saves are backed up
  first. Tested with short saves, not with a long campaign.
- **Shader cache** in `data/shader-cache`, which a rebuild leaves alone: a place that froze the picture on the first visit does not
  the next time. The first visit can still stall.
- Fixed: purple monitors, and menus with a black background after a fade. The play scanner logs freezes and missing pictures too.
- Dark places in Catacrom, Torval and the control level are as readable with ENHANCED GRAPHICS on as with it off.
- **Enhanced sound**, on this menu and below ENHANCED GRAPHICS in GAME SETTINGS: deeper bass, clearer highs and a wider stage.
- Levels load faster: the pause when a level's lighting arrives is gone. The ship's flight plays at its normal speed.
- Multiplayer: no leftover highlight bar in the lobby, and a match shows health, weapons and scores.
- **Responsive controls** is on for new settings: a button reaches the game about 15 ms sooner.
- **Adaptive triggers** (Controls tab) for the PS5 DualSense. Not tested with a real controller yet.
- Your own replacement movies: `data/movies/<sector>.mp4`. The log names each movie's sector. Not tested in a full game yet.
- Fixed: empty message boxes and a black shape over the player in multiplayer, two wrong pictures in split-screen co-op, a start on
  a level that is not on the disc, and a crash when the game was closed during a flight.
- Fixed: menus and the display in a wide picture. The win screen, the title menu and every other menu stay whole and centred; the
  weapons, bolts, d-pad and map go out to the sides, each in one piece, in split screen too.
- The frame counter can sit at the bottom middle (Graphics tab), clear of the game's display.
- `mods/HOW-TO-ADD-TEXTURE-PACKS.txt` explains how to add a texture pack.

## All fixes, December 24 to 29, 2026

**December 29 (v1.42, the newest: online multiplayer)**

- New: online matches for up to 8 players with a lobby. See the [Multiplayer Guide](#multiplayer-guide).
- The other players stood still in a match, and shots did not hurt them.
- Everybody was put in the same team.
- "No network adaptor detected" kept you out of the online menu.
- Some lobby pages came up black: FIND GAME, CREATE GAME and FRIENDS.
- The 3D character in the lobby was cut off at its right side on a wide screen.
- A player whose connection dropped could not get back into the match. The game asks for the place back by itself now.
- Two players on one screen: a brown wall could fill the second player's half on Sarathos.
- New: choose your name. In the lobby: SETTINGS, PLAYER, NAME.
- The game could close by itself when ONLINE PLAY was chosen.
- Opening FRIENDS in the lobby threw you off the server.
- The LOBBY page was empty. It shows the chat rooms and who is there now, and quick chat works.
- Favourite servers asked you to sign in with a launcher that does not exist here. The star is saved on your PC now.
- Friends, clans and stats say that they need a player account, which this version does not have yet. A WEBSITE button there opens this page in your browser.

**December 29 (Beta 1.41)**

- The shots of vehicles and gun turrets could not be seen: Landstalker, hovership, hoverbike, Puma and the turrets on Torval.
- Floors and walls went black in places with ENHANCED GRAPHICS on, such as the tunnel of "Alien Soil" on Sarathos and rooms on
  most other levels.
- Bounced light made places too bright that the sun or a lamp already lights.
- New: "FSR upscaling" on/off in the Enhanced tab. "Upscaling quality" is under Advanced.
- Co-op: the station crashed at the start of a mission after the last fight with Shellshock.
- Co-op: characters were missing from cutscenes, among them Ace Hardlight and Al. If you set up your disc with an older copy, run
  `Set up my disc.cmd` again to get them.
- Co-op: the two views are as wide as the window now, without the pictures at the sides.
- Co-op: each controller stays with its player. The one who closed the menu last became player 1 before.
- New: "Controllers" in the ~ menu picks which controller plays player 1 and which player 2.
- New: a camera distance mod with a slider, in the Mods tab. It is off until you turn it on.
- Several campaigns and co-op games can be loaded from PCSX2 memory cards, each into its own slot.
- The ship was cut off at the sides of the screen while it flew to another planet.
- Co-op: the Cable Launcher and grind rails work. The rail could not be ridden on most levels.
- Online co-op stands still far less on a bad connection: 6 short stops in a minute of a test with delays and lost packets,
  408 before.
- `Build.cmd` makes the code mods too, not only the game.
- Memory cards: a card that PCSX2 keeps as a folder looked empty and could not be picked. It can now, and the cards of the
  PCSX2 on your PC are listed. `~` menu, Storage tab.
- New: "Convert all Deadlocked saves to this game" takes only the Deadlocked saves off a PCSX2 card, each into its own slot.
  "Convert my saves back for PCSX2" writes your saves as a new memory card. Your saves are backed up first.
- The files of the engine are named DeadRAC here instead of OpenRAC.
- New, in its own repository: [Deadlocked Mod Studio](https://github.com/irishblower69-cpu/deadlocked-mod-studio), an app to
  take out and change characters, weapons and textures.
- The scanner's report counted an open ~ menu as a freeze of up to 29 seconds.
- Fewer stops on the first visit to a place: 257 picture set-ups are prepared before play, not 101.
- The landing deck on the Valix Belt disappeared in places while you walked on it.
- Co-op: red, blue and grey lines ran across the split screen. They were the frames of the two maps, and are back in place.
- Flying with the mouse threw the ship's aim all the way up or down. It is steady now.
- New: the keys for vehicles can be changed: `~` menu, Controls tab, "Keyboard and mouse", "Vehicles".

**December 28**

- Water and lava did not show, on 7 of the 12 levels.
- Shaar's snow and the drifting particles of 7 other levels were missing.
- The stars, flame and smoke around the ship on its flight were missing.
- Heavy frame drops in big fights with a PCSX2 texture pack, worst on Kronos.
- Stops of up to 5 seconds in play, seen on levels 5, 10 and 15.
- A stop of 0.14 seconds every few seconds on Shaar.
- A short stop when the weapon vendor opened, with a texture pack.
- Guns fell silent in big fights: up to 256 sounds play at once now, not 48.
- Building: "Build everything" stopped after 25 minutes when the files from the disc were missing. It looks for them first now, and
  says what is missing.
- Building: a second "Build everything" failed with "'math.h' file not found" on some PCs.

**December 27**

- The ship's flight was sped up. It takes about 8 seconds again.
- The picture stopped when a level's lighting arrived.
- A crash when the game was closed during a flight.
- Win screen, title menu and other menus were pulled apart or off centre in a wide picture.
- Weapons, bolts, d-pad and map were split or out of place in a wide picture.
- Panels that wait off screen peeked in at the edges of the win screen.
- The frame counter covered the weapon display. It can be moved now.
- Multiplayer: empty message boxes.
- Multiplayer: a black shape over the player in the lobby.
- Multiplayer: a red bar that stayed lit in the lobby.
- Multiplayer: a match showed no health, weapons or score.
- Parts of Catacrom, Torval and the control level were almost black with ENHANCED GRAPHICS on.
- Two wrong pictures in split-screen co-op.
- The game could be started on a level that is not on the disc.
- A damaged mod file stopped the game with a Windows message.
- The Puma's cannon and the Hovership's missiles could not be fired from the keyboard. Both are on F.
- Stops of up to 3 seconds on the first visit to some rooms.
- Purple monitors in the control room.
- Menus with a black background after a win screen.
- Six functions lost a value that they hand back or pass on.

**December 26**

- The blue health orbs in Catacrom Four could not be destroyed.
- Calls through an address ran the wrong function on some levels, at 13 places.
- Three kinds of objects on levels 4, 10 and 13 never changed state.
- The squadmates' random combat lines were never picked.
- The MULTIPLAYER menu stayed black, and a local match did not start.
- A crash when ENHANCED GRAPHICS started or closed.
- Blocky shadows and light, with SHADOW QUALITY on High.
- The co-op menu showed no address without Tailscale.

**December 24 and 25**

- All 12 levels crashed for a while in the first builds with the complete decompilation.
- Levels 2, 11 and 15 did not find some of the functions they call.
- A level's message boxes could not be answered from the keyboard. Enter and Backspace do it.
- The Landstalker and other vehicles did no damage, except on Dreadzone Station.
- The Landstalker's guns fired into the ground.
- The Landstalker walked sideways while its mortars charged.
- Health pickups lay on the ground and did not heal.
- Vsync did nothing on a 60 Hz screen.

Most were checked in automatic test runs. campaign and co-op have been played up to the final fight with shellshock the rest has been tested by tas tools with logging tools attached . Still open: online co-op and online matches between two PCs are not fully tested yet.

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
   `git clone https://github.com/irishblower69-cpu/deadlocked-beta-1.40 C:\deadlocked`
2. Drop your `.iso` on `Set up my disc.cmd` and wait for "Done".
3. Run `Build everything.cmd` (game, mods and lighting) or `Build.cmd` (game and mods, no lighting) and wait for "Done". It downloads the open-source libraries it needs. The first build is long: 27 minutes on
   our PC (16 threads), after about 5 minutes for the disc.
4. Run `Play Deadlocked.cmd`.

After that, `Build everything.cmd` builds the game, the code mods and the lighting in one go, and only what changed: about 2 minutes
when nothing did. Close the game first. Your saves are backed up and kept.

Warnings that `games/rac1`, `rac2` or `rac3` "could not be checked out" are normal: the other games are not part of this repository.

The build needs the files from step 2. Without them it stops at once and says so. (Older copies went on for 25 minutes and
then failed with messages such as `operand of type 'void'` or `too few arguments to function call`.)

If the build stops, its last lines say why. A missing tool is named there; after a fix, run `Build.cmd` again and it carries on.

The folders `data`, `decomp-ours\baserom`, `DeadRAC-merged\assets` and `DeadRAC-merged\port\build` hold game data from your disc once
you have done this. Do not share or upload them.

## Multiplayer Guide

Online matches for up to **8 players**, on the 11 multiplayer maps, in Conquest, Capture the Flag, Deathmatch, King of the Hill and
Juggernaut. Everyone plays on their own PC and meets in a lobby.

**New here?**

1. Build the game (see "Build and play"). Everyone in a match needs the same version of it.
2. Start `Play Deadlocked.cmd`, choose **MULTIPLAYER**, then **ONLINE PLAY**.
3. Choose **Add a server...**, type the address its owner gave you, such as `example.playit.gg:12345`, and accept the rules. Next time it
   is in the list: pick it and press Enter. More in
   [How to connect to the server](MULTIPLAYER.md#how-to-connect-to-the-server).
4. **FIND GAME** to join a match, or **CREATE GAME** to make one.
5. In the room, press **READY**. The host presses **START GAME**.

The whole guide is in [MULTIPLAYER.md](MULTIPLAYER.md): joining step by step, running your own lobby, safety, and what to do when
something goes wrong. Other players never see your address; whoever runs the lobby does.

**There is no public lobby that is always on yet.** Somebody in your group runs one and gives the others its address; the guide says how.

Tested with eight copies of the game on one PC. It has not been played between different PCs yet.

## Play co-op online

The campaign's two-player mode, over the internet or a home network. It has been tested with two copies on one PC, joined through a
connection made slow and lossy on purpose. It has not been tested between two PCs yet.

Both players need their own disc and a build of the same version of this repository; the game refuses a different one.

1. The host picks HOST ONLINE CO-OP in the main menu and sends the friend the join code and address it shows.
2. The friend picks JOIN ONLINE CO-OP and types both in. Both games start again, connected.
3. When both are connected, the host chooses COOPERATIVE PLAY in the main menu. Either player can use the menus.

`Host co-op game.cmd` and `Join co-op game.cmd` do the same without the menu.

The easiest way to connect is [Tailscale](https://tailscale.com/) on both PCs: the host's address is the 100.x.x.x one it shows.
Without it, the host forwards UDP port 27465 on their router and gives their public address. Windows may ask the host to let the game
through its firewall.

- Co-op has its own saves, in `cards-coop`. The host's are used and are copied to the friend at the start, into `cards-coop-joined`.
  Single-player saves are not touched.
- Both PCs run the whole game and send each other only the buttons, so what you press takes effect a few frames later, more with a slow
  connection, and if one PC stops, the other waits up to 15 seconds for it.
- Code mods are off online, the mouse turns the camera as a stick would, and the glow effect is off.
- The two games are compared every 2 seconds. A message on the screen says so if they no longer match: the host saves, and both start
  again.

## What is here

| Folder or file | What it is |
|---|---|
| `Set up my disc.cmd`, `setup_disc.py` | take what the build and the game need from your disc image |
| `Build.cmd`, `Play Deadlocked.cmd` | build the game and the code mods; play it |
| `Build everything.cmd`, `build-all.sh` | build the game, the code mods and the lighting in one go |
| `DeadRAC-merged/` | the engine |
| `lobby-server/` | the online lobby's server, for whoever runs a lobby |
| `MULTIPLAYER.md` | the multiplayer guide |
| `decomp-ours/` | our decompiled C, prepared for the engine (`config`, `include`, `src`, `tools`) |
| `mods/`, `mods_src/`, `Build code mods.cmd`, `Add a mod.cmd` | code mods with their source, and your own mods |
| `scan-report.py`, `Scan report.cmd` | the play scanner's report |
| `build-ours.sh`, `nb.sh` | the same build from Git Bash; list all of a build's errors |
| `prepare-ours.py`, `plain-prototypes.py`, `fit-c.py`, `fit-signatures.py` | make `decomp-ours` from the decompilation (developers) |
| `play-merged.sh`, `sweep-merged.sh` | hidden test runs of one or more levels (developers) |

The other games' decompilations are not included.

## The asset extractor and mod packer

Take models, pictures and sounds out of your own copy of the game, change them, and put them back as a mod
pack that can be switched off or removed. The game's own files are never changed.

There are two ways to use it:

- **[Deadlocked Mod Studio](https://github.com/irishblower69-cpu/deadlocked-mod-studio)**, an app with buttons
  and a 3D view. The easy way.
- **The command line tools in this repository**, which Mod Studio runs for you.

### What comes out, and what can go back

| | Comes out as | Can go back in |
|---|---|---|
| Characters, enemies, objects, weapons | glTF model with its skeleton, `.png` pictures | yes, with the same number of bones |
| Buildings, plants and small scenery | glTF model, `.png` pictures | yes |
| The ground of a level | glTF model, `.png` pictures | yes, but only as a picture: Ratchet still walks on the old floor |
| Pictures on models and levels | `.png` | yes: `.png`, `.jpg`, `.dds`, `.tga` or `.bmp`, also larger, with the same proportions |
| Sounds | collected while you play | yes: `.wav`, about as long as the original |
| Collision, sky | to look at in Mod Studio | no |

New weapon or skin slots and new levels are not possible: a new model takes the place of one that is there.

### With Mod Studio

1. Build the game first (see "Build and play"): the levels come from your own disc.
2. Get Mod Studio from its [releases](https://github.com/irishblower69-cpu/deadlocked-mod-studio/releases) and
   start it. If it does not find the game: Settings, *Choose the game folder*, the one with `Play Deadlocked.cmd`.
3. **Take it out:** Models tab, choose a level and a model, *Make a project*.
4. **Change it:** stretch it with the sliders, *Paint its pictures*, or open it in Blender.
5. **Pack it:** *Put it in the game*. The model is checked, packed and added to every level.
6. **Look at it:** *Play this level*. With the live link on, a running game shows the change at once.
7. **Share it:** Share tab, *Save as .zip* (for this repository's tools) or *Save as .dlmod* (for Mod Studio).

Its tabs: Models, My projects, Level maps, Textures, Sounds, Packs, Share, Code mods, Live game, Blender,
Settings and How to use. The Blender add-on has not been tried in Blender yet.

### With the command line

Run these in the folder with `Play Deadlocked.cmd`, after the game is set up from your disc. The example is the
Magma Cannon, class 4231.

```
rem 1. Take it out of level 1, into the new folder my-cannon
python DeadRAC-merged\extractor\assets.py export DeadRAC-merged\assets\port\rac4\ntsc my-cannon --level 1 --class 4231

rem 2. Change the .gltf in Blender, or paint the .png files under the same names

rem 3. Pack it and add it to your packs
python DeadRAC-merged\extractor\assets.py import my-cannon --levels DeadRAC-merged\assets\port\rac4\ntsc --into mods\packs --name "My cannon"

rem 4. Put all packs together for the game
"Add a mod.cmd"
```

- Step 3 looks for the same picture in every level, so it can take a few minutes (3 on our PC). Mod Studio remembers what it found and is quicker.
- `--level` and `--class` can be given more than once. Without `--class` a whole level comes out.
- To install somebody's pack, drop its folder or `.zip` on `Add a mod.cmd`.
- To remove one: `python DeadRAC-merged\extractor\overrides.py remove ID --into mods\packs`, then run `Add a mod.cmd`,
  which lists each ID.
- `python DeadRAC-merged\extractor\overrides.py check PACK` checks a pack without installing it.

### Rules for a pack

- Do not add, remove or rename bones, and keep the names of the materials.
- A see-through picture must stay see-through in the same places.
- A model you only stretched, or a picture you only recolored, still holds the game's own art. Share only what you
  made yourself, and never the folders that come from your disc.
- Code mods are programs, not packs: `mods\README.txt` explains them.

## Credits and licenses

DeadRAC is a changed version of other people's free software. It is not made or endorsed by them.

| Part | Based on | License |
|---|---|---|
| The engine (`DeadRAC-merged`) | OpenRAC, by the OpenRAC contributors | GNU GPL, version 3 or later |
| The decompiled C (`decomp-ours`) | OpenRAC's Deadlocked decompilation (rac4-decomp) and its contributors, with matches added here | GNU GPL, version 3 |
| The online lobby's screens | OpenRAC, by the OpenRAC contributors | GNU GPL, version 3 or later |
| The online lobby's server | OpenRAC Server, by the OpenRAC contributors | GNU AGPL, version 3 |

**Changed here, December 2026:** the name, the Deadlocked fixes listed above, local and online co-op, 8-player online play, the
lobby's look and server settings, mods and graphics options.

- The people behind OpenRAC are named in `DeadRAC-merged/CREDITS.md`, and the other libraries in
  `DeadRAC-merged/THIRD_PARTY_NOTICES.md`.
- You may use, change and share this under the same licenses: keep these notices, and share your source too. Whoever runs a changed
  copy of the lobby's server for others must offer them its source as well.
- There is no warranty.

Ratchet & Clank is a trademark of Sony Interactive Entertainment, and the games were developed by Insomniac Games.
This is a fan project, not affiliated with or endorsed by either. No game files are included.

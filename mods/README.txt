Mods for Deadlocked
===================

Model, level texture and sound packs (OpenRAC packs: a folder or .zip with an openrac-mod.json)
  Drop the pack on "Add a mod.cmd". It is checked, copied to mods\packs and used from the next start.
  To take one out:  python DeadRAC-merged\extractor\overrides.py remove ID --into mods\packs
  then run "Add a mod.cmd" once with nothing dropped on it. It lists each mod's ID.

Texture packs, step by step: HOW-TO-ADD-TEXTURE-PACKS.txt, in this folder.

Texture packs made for PCSX2 (names with dashes, in a folder called replacements)
  Put the pack's own pictures and folders in mods\pcsx2-textures. They are used from the next start.
  The pack must be for the US disc, SCUS-97465. Unpack a .rar or .7z first.

Enhanced textures (a second pack made for PCSX2, with a switch)
  Its pictures go in mods\enhanced-textures and are used before those in mods\pcsx2-textures.
  Press ~, open the Mods tab and switch "Enhanced textures" on or off while you play. The level is read again, which takes a moment.
  A new pack here starts switched on.

Texture packs (pictures named by the texture they replace, 16 letters and digits .png)
  Put them in data\texture_packs\rac4-ntsc, in any folders. No other step. Ctrl+F2 in the game shows and hides them.
  To save the game's own pictures with the right names, start the game with OPENRAC_DUMP_TEXTURES set to a folder.

Code mods (.dll)
  Drop the .dll in this folder. It is used from the next start; take it out to remove it.
  Switch each one on and off while you play: press ~ and open the Mods tab. New mods start switched off.
  The game remembers the switches in mods\on-off.txt.
  Ours, made from mods_src by "Build code mods.cmd": infinite health, infinite ammo, moon jump, unbreakable
  vehicles, bolts x10, dread points x10, weapon XP x10, easiest difficulty, camera distance. The example mod only writes to the log.
  A code mod is a program: it can do anything on your PC that you can. Use only ones you trust.
  A mod that crashes in its own code is turned off and the game goes on. The game's log says which mods loaded.
  To make one: copy mods_src\example_mod.c, change it, and run "Build code mods.cmd".
  What a mod can use is in DeadRAC-merged\sdk\include\rac4\mod_api.h.
  A mod can run code each tick, when a level loads and while Ratchet is in a level, read and write the
  game's memory, and call the game's functions by name. It cannot replace a game function yet.

Camera distance (camera_distance.dll)
  Press ~, open the Mods tab and turn on "Camera distance". The slider under it goes from 50 to 300 percent;
  100 is the game's own distance. In solo and on a split screen; in online co-op the game keeps its own.
  The game remembers the slider in mods\values.txt.

Play scanner (play_scanner.dll)
  Press ~, open the Mods tab and turn on "Play scanner". Turn it off when you like: each time on is one scan.
  F9 marks a moment worth looking at. It only reads the game.
  When you close the game, a report opens: the log's errors, crashes, slow moments, and leads for function names.
  It writes text only, no pictures. Scans and reports are in the scans folder: the oldest go when all of them pass 200 MB.
  scans\error-log.txt keeps the errors of every scan in one small file.
  "Scan report.cmd" makes the newest report again.

Replacement movies
  Your own better copy of a movie: data\movies\NUMBER.mp4 (or .mkv, .wmv, .avi). NUMBER is the movie's sector, which the
  game's log writes when it plays.

Button pictures
  If "Choose buttons.cmd" is beside this folder, run it and pick Xbox, PS5 or the sharper PS2 buttons. Used from the next start.

Menu background
  Put your own menu-background.png or menu-background.jpg in this folder. Used from the next start.

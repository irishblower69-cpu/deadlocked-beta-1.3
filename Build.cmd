@echo off
rem Builds the game and the code mods from the files that "Set up my disc.cmd" made. Run it again after a change.
set "ROOT=%~dp0"
cd /d "%~dp0DeadRAC-merged"
set MISSING=
if not exist "..\decomp-ours\baserom\SCUS_974.65.elf" set MISSING=1
for %%n in (00 01 02 04 05 06 07 08 10 11 13 14 15 41) do if not exist "..\decomp-ours\baserom\levels_dump\level_%%n\manifest.json" set MISSING=1
if defined MISSING (echo The files from your disc are missing or not complete.& echo Drop your own disc image on "Set up my disc.cmd" first and wait for "Done".& pause & exit /b 1)
set PYTHONIOENCODING=utf8
set OPENRAC_CI_DEPENDENCY_SOURCES=1
python tools\build_port.py rac4-ntsc --source ..\decomp-ours --no-install-deps
if errorlevel 1 (echo. & echo The build stopped: its message is above.& pause & exit /b 1)
rem The code mods too, for the Mods tab. The game can be played without them.
set NO_PAUSE=1
call "%ROOT%Build code mods.cmd"
if errorlevel 1 (echo. & echo The game is built, but not every code mod: the lines above say why.) else (echo. & echo Done. Next: run "Play Deadlocked.cmd".)
pause

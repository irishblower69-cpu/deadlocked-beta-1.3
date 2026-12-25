@echo off
rem Builds the game from the files that "Set up my disc.cmd" made. Run it again after a change.
cd /d "%~dp0OpenRAC-merged"
if not exist "..\decomp-ours\baserom\levels_dump\level_41\manifest.json" (echo Drop your own disc image on "Set up my disc.cmd" first.& pause & exit /b 1)
set PYTHONIOENCODING=utf8
set OPENRAC_CI_DEPENDENCY_SOURCES=1
python tools\build_port.py rac4-ntsc --source ..\decomp-ours --no-install-deps
if errorlevel 1 (echo. & echo The build stopped: its message is above.) else (echo. & echo Done. Next: run "Play Deadlocked.cmd".)
pause

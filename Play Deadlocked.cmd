@echo off
cd /d "%~dp0OpenRAC-merged\port\build\release"
if not exist openrac-rac4-ntsc.exe (echo Run "Build.cmd" first.& pause & exit /b 1)
if not exist "%~dp0cards-merged" mkdir "%~dp0cards-merged"
call "%~dp0back-up-saves.cmd"
set "MODS="
if exist "%~dp0mods\in-game\.openrac-stack" set MODS=--mods "%~dp0mods\in-game"
if exist "%~dp0mods\pcsx2-textures" set "OPENRAC_PCSX2_TEXTURE_PACK=%~dp0mods\pcsx2-textures"
.\openrac-rac4-ntsc.exe --data "%~dp0data" --levels "%~dp0OpenRAC-merged\assets\port\rac4\ntsc" --cards "%~dp0cards-merged" --window --dll-mods "%~dp0mods" %MODS% %*
if errorlevel 1 pause

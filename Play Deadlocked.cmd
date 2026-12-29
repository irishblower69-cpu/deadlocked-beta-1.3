@echo off
cd /d "%~dp0OpenRAC-merged\port\build\release"
if not exist openrac-rac4-ntsc.exe (echo Run "Build.cmd" first.& pause & exit /b 1)
if not exist "%~dp0cards-merged" mkdir "%~dp0cards-merged"
call "%~dp0back-up-saves.cmd"
set "MODS="
rem Seconds before each line of the log: the play scanner's report places errors by them.
set OPENRAC_LOG_TIME=1
if exist "%~dp0mods\in-game\.openrac-stack" set MODS=--mods "%~dp0mods\in-game"
if exist "%~dp0mods\pcsx2-textures" set "OPENRAC_PCSX2_TEXTURE_PACK=%~dp0mods\pcsx2-textures"
rem The effects to prepare while a level loads, so that the picture does not freeze when one first shows.
xcopy "%~dp0OpenRAC-merged\port\game\rac4-ntsc\known_pipelines.manifest" "%~dp0data\shader-cache\" /d /y /q >nul 2>nul
.\openrac-rac4-ntsc.exe --data "%~dp0data" --levels "%~dp0OpenRAC-merged\assets\port\rac4\ntsc" --cards "%~dp0cards-merged" --window --dll-mods "%~dp0mods" %MODS% %*
if errorlevel 1 pause
rem A report opens when the play scanner was on (Mods tab, ~).
cd /d "%~dp0"
where python >nul 2>nul && python "%~dp0scan-report.py" --new

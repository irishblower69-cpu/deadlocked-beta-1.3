@echo off
rem Online co-op: you are player 1. Your friend runs "Join co-op game.cmd" with your address and the join code.
cd /d "%~dp0DeadRAC-merged\port\build\release"
rem Co-op has saves of its own: your single-player saves are not touched.
if not exist "%~dp0cards-coop" mkdir "%~dp0cards-coop"
set OPENRAC_LOG_TIME=1
echo Tell your friend your address and the join code shown below.
echo The easiest way is to both use Tailscale: your address is then the 100.x.x.x one it shows.
echo Without it, forward UDP port 27465 on your router to this PC.
echo.
rem The effects to prepare while a level loads, so that the picture does not freeze when one first shows.
xcopy "%~dp0DeadRAC-merged\port\game\rac4-ntsc\known_pipelines.manifest" "%~dp0data\shader-cache\" /d /y /q >nul 2>nul
.\deadrac-rac4-ntsc.exe --data "%~dp0data" --levels "%~dp0DeadRAC-merged\assets\port\rac4\ntsc" --cards "%~dp0cards-coop" --window --coop-host 27465
pause

@echo off
rem Online co-op: you are player 2. You need the host's address and join code, and the same version of the game.
cd /d "%~dp0DeadRAC-merged\port\build\release"
rem A copy of the host's co-op saves goes here; what was here before is kept beside it.
if not exist "%~dp0cards-coop-joined" mkdir "%~dp0cards-coop-joined"
set OPENRAC_LOG_TIME=1
set /p "ADDRESS=Your friend's address: "
set /p "CODE=Join code: "
rem The effects to prepare while a level loads, so that the picture does not freeze when one first shows.
xcopy "%~dp0DeadRAC-merged\port\game\rac4-ntsc\known_pipelines.manifest" "%~dp0data\shader-cache\" /d /y /q >nul 2>nul
.\deadrac-rac4-ntsc.exe --data "%~dp0data" --levels "%~dp0DeadRAC-merged\assets\port\rac4\ntsc" --cards "%~dp0cards-coop-joined" --window --coop-join "%ADDRESS%" --coop-code "%CODE%"
pause

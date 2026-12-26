@echo off
rem Online co-op: you are player 2. You need the host's address and join code, and the same version of the game.
cd /d "%~dp0OpenRAC-merged\port\build\release"
rem A copy of the host's co-op saves goes here; what was here before is kept beside it.
if not exist "%~dp0cards-coop-joined" mkdir "%~dp0cards-coop-joined"
set OPENRAC_LOG_TIME=1
set /p "ADDRESS=Your friend's address: "
set /p "CODE=Join code: "
.\openrac-rac4-ntsc.exe --data "%~dp0data" --levels "%~dp0OpenRAC-merged\assets\port\rac4\ntsc" --cards "%~dp0cards-coop-joined" --window --coop-join "%ADDRESS%" --coop-code "%CODE%"
pause

@echo off
cd /d "%~dp0OpenRAC-merged\port\build\release"
if not exist openrac-rac4-ntsc.exe (echo Run "Build.cmd" first.& pause & exit /b 1)
if not exist "%~dp0cards-merged" mkdir "%~dp0cards-merged"
.\openrac-rac4-ntsc.exe --data "%~dp0data" --levels "%~dp0OpenRAC-merged\assets\port\rac4\ntsc" --cards "%~dp0cards-merged" --window %*
if errorlevel 1 pause

@echo off
rem Drop a mod (a folder or a .zip) on this file to install it. With nothing dropped it lists the mods and applies changes.
setlocal
set "HERE=%~dp0"
set "TOOL=%HERE%DeadRAC-merged\extractor\overrides.py"
set "PACKS=%HERE%mods\packs"
if not exist "%PACKS%" mkdir "%PACKS%"
if "%~1"=="" goto apply
python "%TOOL%" add "%~1" --into "%PACKS%"
if errorlevel 1 goto failed
:apply
python "%TOOL%" list --into "%PACKS%"
python "%TOOL%" stack --into "%PACKS%" --out "%HERE%mods\in-game" --levels "%HERE%DeadRAC-merged\assets\port\rac4\ntsc"
if errorlevel 1 goto failed
echo.
echo Done. Start the game with Play Deadlocked.cmd.
if not defined NO_PAUSE pause
exit /b 0
:failed
echo.
echo The mod was not installed: the lines above say why.
if not defined NO_PAUSE pause
exit /b 1

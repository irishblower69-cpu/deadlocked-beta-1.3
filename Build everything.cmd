@echo off
rem Builds the game, the mods and the lighting in one go. Run it again after any change: only what changed is made again.
setlocal
cd /d "%~dp0"
title Build everything
set "BASH=%ProgramFiles%\Git\bin\bash.exe"
if not exist "%BASH%" for /f "delims=" %%G in ('where git 2^>nul') do if exist "%%~dpG..\bin\bash.exe" set "BASH=%%~dpG..\bin\bash.exe"
if not exist "%BASH%" (echo Git for Windows is needed: https://git-scm.com/download/win& pause & exit /b 1)
"%BASH%" -l build-all.sh
set R=%ERRORLEVEL%
if not defined NO_PAUSE pause
exit /b %R%

@echo off
rem Makes each .c file in mods_src into a code mod: mods\NAME.dll. Needs LLVM (clang), as the game's build does.
setlocal
rem Once more, in Visual Studio's build environment.
if defined IN_BUILD_ENV goto make
python "%~dp0in-build-env.py" "%~f0"
set R=%ERRORLEVEL%
if "%R%"=="9" if not defined NO_PAUSE pause
exit /b %R%
:make
set "HERE=%~dp0"
set "CLANG=clang"
where clang >nul 2>nul || set "CLANG=%ProgramFiles%\LLVM\bin\clang.exe"
set FAILED=
if not exist "%HERE%mods" mkdir "%HERE%mods"
for %%F in ("%HERE%mods_src\*.c") do call :one "%%~fF" "%%~nF"
if not defined FAILED echo Done. Start the game with Play Deadlocked.cmd.
if not defined NO_PAUSE pause
if defined FAILED exit /b 1
exit /b 0
:one
"%CLANG%" -shared -O2 -Wall -Wno-unused-function -D_CRT_SECURE_NO_WARNINGS -I "%HERE%OpenRAC-merged\sdk\include" "%~1" -o "%HERE%mods\%~2.dll"
if errorlevel 1 (
  echo %~2 was not made: the lines above say why. If the game is running, close it first.
  set FAILED=1
) else (
  echo made mods\%~2.dll
)
del /q "%HERE%mods\%~2.lib" "%HERE%mods\%~2.exp" 2>nul
exit /b 0

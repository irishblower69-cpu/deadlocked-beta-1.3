@echo off
rem Builds the lobby server. Needs Java 25 (https://adoptium.net) and, the first time, the internet.
setlocal
cd /d "%~dp0"
where java >nul 2>nul
if errorlevel 1 (
    echo Java 25 is needed. Get it from https://adoptium.net and start this again.
    pause
    exit /b 1
)
call "%~dp0gradlew.bat" --no-daemon :server:assemble
if errorlevel 1 (
    echo.
    echo The lobby server was not built. The lines above say why.
    pause
    exit /b 1
)
echo.
echo Done. Start it with home-lobby\Start Lobby.cmd
if not "%1"=="quiet" pause

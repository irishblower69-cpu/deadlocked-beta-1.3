@echo off
setlocal
title Deadlocked Lobby
cd /d "%~dp0"
set "JAR=%~dp0openrac-server.jar"
if not exist "%JAR%" set "JAR=%~dp0..\services\server\build\libs\openrac-server-1.0.0.jar"
if not exist "%JAR%" (
    echo The lobby program is missing: start "Build lobby server.cmd" in the folder above first.
    pause
    exit /b 1
)
where java >nul 2>nul
if errorlevel 1 (
    echo Java 25 is needed. Get it from https://adoptium.net and start this again.
    pause
    exit /b 1
)
if not exist run mkdir run
copy /y settings.txt run\.env >nul
cd run
:again
echo %date% %time%  The lobby starts. Close this window to stop it.
rem A memory limit, so that a flood of connections cannot slow down the whole PC.
java -Xmx768m -XX:+UseZGC -jar "%JAR%"
echo %date% %time%  The lobby stopped. It starts again in 10 seconds.
timeout /t 10 /nobreak >nul
goto again

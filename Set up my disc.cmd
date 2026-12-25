@echo off
rem Drop your own disc image (.iso) on this file.
cd /d "%~dp0"
where python >nul 2>nul || (echo Python 3.11 or newer is needed: https://www.python.org/downloads/ & pause & exit /b 1)
if "%~1"=="" (echo Drop your own Ratchet: Deadlocked disc image onto this file.& pause & exit /b 1)
python setup_disc.py "%~1"
pause

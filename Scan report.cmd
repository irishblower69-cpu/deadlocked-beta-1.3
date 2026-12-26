@echo off
rem Makes and opens the report of the newest play scan, or of the scans dropped on this file.
cd /d "%~dp0"
python "%~dp0scan-report.py" %*
pause

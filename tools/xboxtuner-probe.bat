@echo off
rem Avvia xboxtuner-probe.ps1 (sola lettura). L'output va anche in xboxtuner-probe.txt sul Desktop.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0xboxtuner-probe.ps1"
echo.
pause

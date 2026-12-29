@echo off
setlocal
set "runner=%~1"
if not defined runner set /p "runner=VISE runner directory: "
if not defined runner exit /b 1
set "runner=%runner:"=%"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0install.ps1" -Target "%runner%"
if errorlevel 1 (pause & exit /b 1)
echo Ready.
pause

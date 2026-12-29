@echo off
setlocal
cd /d "%~dp0"
set "cm=cmake.exe"
where cmake.exe >nul 2>&1
if errorlevel 1 (
 for /f "usebackq tokens=*" %%I in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -find Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe`) do set "cm=%%I"
)
"%cm%" -S . -B build -G "Visual Studio 17 2022" -A x64 || exit /b 1
"%cm%" --build build --config Release --parallel 5 || exit /b 1
for %%I in ("%cm%") do set "ct=%%~dpIctest.exe"
if not exist "%ct%" set "ct=ctest.exe"
"%ct%" --test-dir build -C Release --timeout 30 --output-on-failure || exit /b 1
build\Release\preview.exe || exit /b 1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools\package.ps1
exit /b %errorlevel%

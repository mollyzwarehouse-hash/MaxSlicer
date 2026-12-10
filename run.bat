@echo off
setlocal
cd /d "%~dp0"
if exist "build\Release\MaxSlice.exe" (
  start "" "build\Release\MaxSlice.exe"
  exit /b 0
)
if exist "build\MaxSlice.exe" (
  start "" "build\MaxSlice.exe"
  exit /b 0
)
echo MaxSlice Native has not been built yet.
echo Run build.bat first from a Visual Studio Developer PowerShell or Command Prompt.
pause

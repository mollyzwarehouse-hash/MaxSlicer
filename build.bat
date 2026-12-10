@echo off
setlocal EnableExtensions
cd /d "%~dp0"

where cmake >nul 2>nul
if errorlevel 1 (
  echo CMake was not found. Install CMake 3.24 or newer.
  pause
  exit /b 1
)
where git >nul 2>nul
if errorlevel 1 (
  echo Git was not found. Install Git for Windows; CMake downloads Dear ImGui and the 3MF libraries.
  pause
  exit /b 1
)

rem Pick the installed Visual Studio generation when CMake supports it.
set "VS_GENERATOR="
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSWHERE%" (
  for /f "usebackq tokens=1 delims=." %%V in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationVersion`) do set "VS_MAJOR=%%V"
)
if "%VS_MAJOR%"=="18" set "VS_GENERATOR=Visual Studio 18 2026"
if "%VS_MAJOR%"=="17" set "VS_GENERATOR=Visual Studio 17 2022"

if defined VS_GENERATOR (
  cmake --help | findstr /C:"%VS_GENERATOR%" >nul
  if errorlevel 1 set "VS_GENERATOR="
)

if defined VS_GENERATOR (
  echo Using %VS_GENERATOR% x64 generator.
  cmake -S . -B build -G "%VS_GENERATOR%" -A x64
) else (
  echo Using CMake's default generator. Run from a Visual Studio Developer shell if no compiler is detected.
  cmake -S . -B build
)
if errorlevel 1 goto failed

cmake --build build --config Release --target MaxSlice maxslice_core_tests --parallel
if errorlevel 1 goto failed
ctest --test-dir build -C Release --output-on-failure
if errorlevel 1 goto failed

echo.
echo Build and core tests completed.
if exist "build\Release\MaxSlice.exe" (
  echo Launching build\Release\MaxSlice.exe
  start "" "build\Release\MaxSlice.exe"
) else if exist "build\MaxSlice.exe" (
  echo Launching build\MaxSlice.exe
  start "" "build\MaxSlice.exe"
)
exit /b 0

:failed
echo.
echo Build or test failed. Read the CMake output above.
pause
exit /b 1

@echo off
rem Builds DS2Fix, runs unit tests, and verifies hooks against the installed game exe (if present).
rem Usage: build.bat [path\to\Darksiders2.exe]
setlocal
set "ROOT=%~dp0"
rem Keep compiler temp files off C: (it can run out of space).
if not exist "%ROOT%build\tmp" mkdir "%ROOT%build\tmp"
set "TEMP=%ROOT%build\tmp"
set "TMP=%ROOT%build\tmp"

rem Find Visual Studio 2022 (Build Tools, Community, Professional, ...) with the C++ tools.
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
set "VSDIR="
if exist "%VSWHERE%" for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
if "%VSDIR%"=="" set "VSDIR=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools"
if not exist "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" (
    echo Visual Studio 2022 with the C++ tools was not found. Install "Build Tools for Visual Studio 2022"
    echo with the "Desktop development with C++" workload.
    exit /b 1
)
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
cmake -S "%ROOT%." -B "%ROOT%build" -G Ninja -DCMAKE_BUILD_TYPE=Release || exit /b 1
cmake --build "%ROOT%build" || exit /b 1

echo.
echo === Input check ===
powershell -NoProfile -ExecutionPolicy Bypass -File "%ROOT%tools\inputcheck.ps1" || exit /b 1

echo.
echo === Unit tests ===
ctest --test-dir "%ROOT%build" --output-on-failure || exit /b 1

echo.
echo === Patch check ===
set "EXE=%~1"
rem No path given: look the game up in the Steam libraries.
if "%EXE%"=="" for /f "usebackq delims=" %%i in (`powershell -NoProfile -ExecutionPolicy Bypass -File "%ROOT%tools\findgame.ps1"`) do set "EXE=%%i"
if exist "%EXE%" (
    "%ROOT%build\patchcheck.exe" "%EXE%" || exit /b 1
) else (
    echo Game exe not found ^(give its path: build.bat "path\to\Darksiders2.exe"^), skipping patch check.
)

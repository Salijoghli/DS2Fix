@echo off
rem Builds DS2Fix, runs unit tests, and verifies hooks against the installed game exe (if present).
rem Usage: build.bat [path\to\Darksiders2.exe]
setlocal
set "ROOT=%~dp0"
rem Keep compiler temp files off C: (it can run out of space).
if not exist "%ROOT%build\tmp" mkdir "%ROOT%build\tmp"
set "TEMP=%ROOT%build\tmp"
set "TMP=%ROOT%build\tmp"

call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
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
if "%EXE%"=="" set "EXE=D:\steam\steamapps\common\Darksiders II Deathinitive Edition\Darksiders2.exe"
if exist "%EXE%" (
    "%ROOT%build\patchcheck.exe" "%EXE%" || exit /b 1
) else (
    echo Game exe not found at "%EXE%", skipping patch check.
)

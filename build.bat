@echo off
setlocal EnableExtensions EnableDelayedExpansion

rem ---------------------------------------------------------------------------
rem  Configure + build gem-service, host_sim and secs-tests via CMake + Ninja.
rem
rem  Requirements: Visual Studio (Desktop development with C++) and CMake.
rem
rem  Run this from an "x64 Native Tools Command Prompt for VS".
rem  From a normal terminal, point VCVARS at your vcvars64.bat first:
rem    set "VCVARS=C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"
rem    build.bat
rem ---------------------------------------------------------------------------

if defined VCVARS call "%VCVARS%" >nul
where cl >nul 2>nul
if errorlevel 1 (
    echo [build] cl.exe is not in PATH.
    echo         Open an "x64 Native Tools Command Prompt for VS" and run build.bat from there,
    echo         or set VCVARS to the full path of your vcvars64.bat.
    exit /b 1
)

set "CMAKE="
for /f "delims=" %%i in ('where cmake 2^>nul') do if not defined CMAKE set "CMAKE=%%i"

if defined VCVARS (
    for %%i in ("!VCVARS!") do set "VCVARS_DIR=%%~dpi"
    for %%i in ("!VCVARS_DIR!..\..\..") do set "VSROOT=%%~fi"
    if exist "!VSROOT!\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe" (
        set "PATH=!VSROOT!\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;!PATH!"
    )
    if not defined CMAKE if exist "!VSROOT!\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" (
        set "CMAKE=!VSROOT!\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
    )
)

if not defined CMAKE (
    echo [build] cmake.exe was not found. Install CMake and add it to PATH,
    echo         or install the "C++ CMake tools for Windows" component in Visual Studio.
    exit /b 1
)

echo === configure ===
"%CMAKE%" -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
if errorlevel 1 (echo CONFIGURE FAILED & exit /b 1)

echo === build ===
"%CMAKE%" --build build
if errorlevel 1 (echo BUILD FAILED & exit /b 1)

for %%i in ("!CMAKE!") do set "CMAKE_BIN=%%~dpi"
echo === done ===
echo Tests:  "!CMAKE_BIN!ctest.exe" --test-dir build --output-on-failure


@echo off
setlocal
title Furnace dev260 Builder

cd /d "%~dp0"

echo ==========================================
echo          FURNACE dev260 BUILDER
echo ==========================================
echo.

where cmake >nul 2>&1
if errorlevel 1 (
    echo ERROR: CMake was not found.
    goto failed
)

where ninja >nul 2>&1
if errorlevel 1 (
    echo ERROR: Ninja was not found.
    goto failed
)

where cl >nul 2>&1
if errorlevel 1 (
    echo ERROR: MSVC is not initialized.
    echo Run this from the x64 Native Tools Command Prompt.
    goto failed
)

echo [1/3] Updating Git submodules...
git submodule sync --recursive
if errorlevel 1 goto failed

git submodule update --init --recursive
if errorlevel 1 goto failed

echo.
echo [2/3] Configuring Furnace...
cmake -S . -B build-msvc -G Ninja -DCMAKE_C_COMPILER=cl -DCMAKE_CXX_COMPILER=cl -DCMAKE_RC_COMPILER=rc -DPKG_CONFIG_EXECUTABLE=PKG_CONFIG_EXECUTABLE-NOTFOUND
if errorlevel 1 goto failed

echo.
echo [3/3] Building Furnace...
cmake --build build-msvc --parallel
if errorlevel 1 goto failed

echo.
echo ==========================================
echo          BUILD SUCCESSFUL!
echo ==========================================
echo.
echo Executable: build-msvc\furnace.exe
echo.
pause
exit /b 0

:failed
echo.
echo ==========================================
echo             BUILD FAILED!
echo ==========================================
echo.
pause
exit /b 1


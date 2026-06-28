@echo off
REM Build script for weirdness_extreme_filter on Windows

setlocal enabledelayedexpansion

if not exist "build" mkdir build

echo Compiling weirdness_extreme_filter...
cd build
cmake ..
cmake --build . --config Release

if errorlevel 1 (
    echo Build failed!
    exit /b 1
)

echo Build successful!
echo Executable: build\Release\weirdness_extreme_filter.exe

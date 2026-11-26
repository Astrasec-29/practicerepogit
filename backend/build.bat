@echo off
setlocal

where gcc >nul 2>nul
if errorlevel 1 (
    echo Error: GCC was not found. Install MinGW and add its bin folder to PATH.
    exit /b 1
)

gcc "%~dp0server.c" -o "%~dp0server.exe" -lws2_32
if errorlevel 1 (
    echo Build failed.
    exit /b 1
)

echo Build successful: "%~dp0server.exe"

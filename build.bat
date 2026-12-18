@echo off
chcp 65001 >nul
echo Building Highway Racer...
gcc -O2 -std=c99 -Wall -o racing.exe main.c
if errorlevel 1 (
    echo Build FAILED.
    pause
    exit /b 1
)
echo Build OK. Starting game...
racing.exe

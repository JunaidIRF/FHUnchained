@echo off
rem Used by the build files: puts a 64-bit MinGW gcc on PATH. One that is on PATH already is taken, else MSYS2's in C:\msys64.
where gcc >nul 2>&1 && where g++ >nul 2>&1 && exit /b 0
if exist "C:\msys64\ucrt64\bin\g++.exe" (
    set "PATH=C:\msys64\ucrt64\bin;%PATH%"
    exit /b 0
)
echo [ERROR] gcc / g++ not found. Install MSYS2 and its ucrt64 gcc (docs\BUILDING.md), or put your MinGW-w64 on PATH.
exit /b 1

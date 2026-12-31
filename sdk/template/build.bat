@echo off
rem Builds every .c file of this folder into <folder name>.dll and puts it into FHUnchained\mods.
rem Needs GCC (MSYS2, https://www.msys2.org, then: pacman -S mingw-w64-ucrt-x86_64-gcc) or Visual Studio's C++ tools.
setlocal enabledelayedexpansion
cd /d "%~dp0"
for %%I in (.) do set "NAME=%%~nxI"
rem fhu_api.h: the sdk folder this folder is in (sdk\NAME, sdk\examples\NAME)
set "SDK=.."
if not exist "%SDK%\fhu_api.h" set "SDK=..\.."
if not exist "%SDK%\fhu_api.h" (echo fhu_api.h not found: keep this folder inside the sdk folder. & goto :fail)
set "MODS=%SDK%\..\mods"
if exist C:\msys64\ucrt64\bin\gcc.exe set "PATH=C:\msys64\ucrt64\bin;%PATH%"
where gcc >nul 2>nul
if not errorlevel 1 (
    gcc -shared -O2 -Wall -static-libgcc -I"%SDK%" -o "%NAME%.dll" *.c || goto :fail
    goto :copy
)
where cl >nul 2>nul
if errorlevel 1 (
    for /f "usebackq delims=" %%V in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -property installationPath 2^>nul`) do call "%%V\VC\Auxiliary\Build\vcvars64.bat" >nul
)
where cl >nul 2>nul
if errorlevel 1 (echo No C compiler found. Install MSYS2 ^(see the top of this file^) or Visual Studio with C++. & goto :fail)
cl /nologo /LD /O2 /W3 /D_CRT_SECURE_NO_WARNINGS /I"%SDK%" /Fe"%NAME%.dll" *.c user32.lib || goto :fail
del *.obj "%NAME%.exp" "%NAME%.lib" >nul 2>nul
:copy
if not exist "%MODS%" mkdir "%MODS%"
rem a mod with its own folder (pictures ...) goes into that one
set "TO=%MODS%\%NAME%.dll"
if exist *.png (
    if not exist "%MODS%\%NAME%" mkdir "%MODS%\%NAME%"
    copy /y *.png "%MODS%\%NAME%\" >nul
    set "TO=%MODS%\%NAME%\%NAME%.dll"
)
copy /y "%NAME%.dll" "%TO%" >nul 2>nul
if errorlevel 1 (
    copy /y "%NAME%.dll" "%TO%.new" >nul || goto :fail
    echo Built. The game is running: the new version is used at its next start.
) else echo Built and copied to the mods folder: %NAME%.dll. Start the game.
del "%NAME%.dll" >nul 2>nul
if not "%1"=="nopause" pause
exit /b 0
:fail
echo [ERROR] not built.
if not "%1"=="nopause" pause
exit /b 1

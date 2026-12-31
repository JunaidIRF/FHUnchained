@echo off
rem Builds the mod into build\ (docs\BUILDING.md).
rem   build.bat            version.dll, OfflineTool.exe, the example mods and the emulator DLL
rem   build.bat dll | tool | mods | upc | preview     only that part
rem   build.bat test       the tests that need no game (builds the dll, the tool and the preview first)
setlocal
cd /d "%~dp0"
if "%~1"=="" (
    for %%T in (dll tool mods upc) do call :%%T || goto :fail
    exit /b 0
)
for %%T in (dll tool mods upc preview test) do if /i "%~1"=="%%T" (
    call :%%T || goto :fail
    exit /b 0
)
echo Usage: build.bat [dll ^| tool ^| mods ^| upc ^| preview ^| test]
exit /b 1

:dll
call src\build.bat
exit /b
:tool
call tools\offlinetool\build.bat
exit /b
:mods
call examples\build.bat
exit /b
:upc
call upc_emulator\build.bat
exit /b
:preview
call src\preview\build.bat
exit /b
:test
call src\build.bat && call tools\offlinetool\build.bat && call src\preview\build.bat && call tests\unit\run_tests.bat
exit /b
:fail
echo [ERROR] build failed
exit /b 1

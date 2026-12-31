@echo off
rem Builds build\upc\upc_r2_loader64.dll (see README.md here: what it is, and that the game may not need it).
setlocal
cd /d "%~dp0.."
call tools\find_gcc.bat || exit /b 1
if not exist build\upc mkdir build\upc
gcc -shared -O2 -o build/upc/upc_r2_loader64.dll upc_emulator/upc_emu_full.c upc_emulator/upc_r2_proxy.def -lkernel32 -luser32 -ladvapi32 -lshell32 -lshlwapi || exit /b 1
echo Built build\upc\upc_r2_loader64.dll
exit /b 0

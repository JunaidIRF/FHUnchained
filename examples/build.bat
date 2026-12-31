@echo off
rem Builds the example mods into build\mods (the game loads <mod folder>\mods\*.dll and mods\<name>\<name>.dll).
rem Any C compiler that makes Windows x64 DLLs works.
setlocal
cd /d "%~dp0.."
call tools\find_gcc.bat || exit /b 1
if not exist build\mods\imagedemo mkdir build\mods\imagedemo
for %%M in (cardduel commanddemo emotewheel fightdemo lastman mapedit movetweak movewatch optionsdemo prophunt randmodcards survival) do (
    gcc -shared -O2 -Wall -static-libgcc -Isdk -o build/mods/%%M.dll examples/%%M/%%M.c || exit /b 1
)
rem a mod with its own folder: the DLL and its pictures
gcc -shared -O2 -Wall -static-libgcc -Isdk -o build/mods/imagedemo/imagedemo.dll examples/imagedemo/imagedemo.c || exit /b 1
copy /y examples\imagedemo\*.png build\mods\imagedemo\ >nul || exit /b 1
echo Built the example mods in build\mods
exit /b 0

@echo off
rem Overlay tools that need the game's files but not the running game, into build\preview:
rem   ov_preview.exe  draws the real overlay screens (overlay.cpp) with the game's pictures and fonts into a .bmp
rem                   ov_preview.exe out.bmp 1920 1080 cards 700 500     (screen: panel, cards ..., then mouse x y)
rem   ga_test.exe     loads every overlay picture and font from the .forge files and makes D3D11 textures
rem   look_test.exe   the same for the looks' pictures
rem They look for the game in the folder above the repo; set FHU_GAME for another place.
setlocal
cd /d "%~dp0..\.."
call tools\find_gcc.bat || exit /b 1
if not exist build\obj\imgui.o call src\build.bat || exit /b 1
if not exist build\preview mkdir build\preview
set "XINC=-Isrc -Isrc/overlay -Isdk -Ithird_party -Ithird_party/imgui"
set "O=build/obj"
set "IMGUI=%O%/imgui.o %O%/imgui_draw.o %O%/imgui_tables.o %O%/imgui_widgets.o %O%/imgui_impl_dx11.o %O%/imgui_impl_win32.o"
g++ -c -O2 -std=c++17 -DGA_TEST %XINC% -o build/preview/game_assets_test.o src/overlay/game_assets.cpp || exit /b 1
g++ -O1 -std=c++17 -DNDEBUG -DIMGUI_DISABLE_OBSOLETE_FUNCTIONS %XINC% -o build/preview/ov_preview.exe src/preview/ov_preview.cpp build/preview/game_assets_test.o %IMGUI% -static -ld3d11 -ldxgi -ld3dcompiler_47 -ldwmapi -lgdi32 -lwindowscodecs -lole32 -luuid || exit /b 1
for %%T in (ga_test look_test) do g++ -O2 -std=c++17 -DGA_TEST %XINC% -o build/preview/%%T.exe src/preview/%%T.cpp build/preview/game_assets_test.o -static -ld3d11 || exit /b 1
echo Built ov_preview.exe, ga_test.exe and look_test.exe in build\preview
exit /b 0

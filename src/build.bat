@echo off
rem Builds build\version.dll: version_proxy.c (it includes the other .c files), the overlay and Dear ImGui.
setlocal
cd /d "%~dp0.."
call tools\find_gcc.bat || exit /b 1
if not exist build\obj mkdir build\obj
set "CINC=-Isrc -Isrc/features -Isrc/moves -Isdk"
set "XINC=-Isrc -Isrc/overlay -Isdk -Ithird_party -Ithird_party/imgui"
set "IG=third_party/imgui"
gcc -c -O2 -Wall -Wno-unknown-pragmas -Wno-format-truncation %CINC% -o build/obj/version_proxy.o src/version_proxy.c || exit /b 1
for %%F in (%IG%/imgui.cpp %IG%/imgui_draw.cpp %IG%/imgui_tables.cpp %IG%/imgui_widgets.cpp %IG%/backends/imgui_impl_dx11.cpp %IG%/backends/imgui_impl_win32.cpp src/overlay/game_assets.cpp src/overlay/overlay.cpp) do (
    g++ -c -O2 -std=c++17 -DNDEBUG -DIMGUI_DISABLE_OBSOLETE_FUNCTIONS %XINC% -o build/obj/%%~nF.o %%F || exit /b 1
)
g++ -shared -O2 -static-libgcc -static-libstdc++ -static -o build/version.dll build/obj/*.o src/version_proxy.def -lws2_32 -liphlpapi -ld3d11 -ldxgi -ld3dcompiler_47 -ldwmapi -lgdi32 -lwindowscodecs -lole32 -luuid -lwinmm -lpsapi || exit /b 1
for %%I in (build\version.dll) do echo Built build\version.dll - %%~zI bytes
exit /b 0

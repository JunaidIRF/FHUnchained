@echo off
rem The tests that need no running game: the DLL's move editor, LAN, crash and cloth code (C, with stubs) and OfflineTool's pages (without a window).
rem "build.bat test" in the repo's folder builds what they need and runs them. The last ones compare OfflineTool with the in-game tool
rem (build\preview), which draws with the game's fonts: the game has to be in the folder above the repo, or set FHU_GAME.
rem FHU_NO_GAME=1 (the workflow on GitHub): without the tests that need the game's files.
setlocal
cd /d "%~dp0"
call ..\..\tools\find_gcc.bat || exit /b 1
set "B=..\..\build\tests"
if not exist %B% mkdir %B%
set "CC=gcc -Wall -Wno-unused-function -Wno-format-truncation -I../../src -I../../src/features -I../../src/moves -I../../sdk"
%CC% -O1 -o %B%\test_moves_link.exe test_moves_link.c || goto :fail
%B%\test_moves_link.exe | findstr /b /c:"OK:" || goto :fail
%CC% -O1 -o %B%\test_nonet.exe test_nonet.c -lws2_32 -liphlpapi || goto :fail
%B%\test_nonet.exe | findstr /c:"all ok" || goto :fail
%CC% -O1 -o %B%\test_bigfix.exe test_bigfix.c || goto :fail
%B%\test_bigfix.exe | findstr /c:"all ok" || goto :fail
%CC% -O1 -o %B%\test_logs.exe test_logs.c || goto :fail
%B%\test_logs.exe | findstr /b /c:"OK:" || goto :fail
gcc -O2 -shared -w -o %B%\crashmod.dll crashmod.c || goto :fail
%CC% -O2 -o %B%\test_modguard.exe test_modguard.c || goto :fail
%B%\test_modguard.exe | findstr /b /c:"OK:" || goto :fail
if not defined FHU_NO_GAME ( %CC% -O2 -o %B%\test_clothfix.exe test_clothfix.c || goto :fail )
if not defined FHU_NO_GAME ( %B%\test_clothfix.exe | findstr /c:"all ok" || goto :fail )
if not defined FHU_NO_GAME ( %CC% -O1 -o %B%\test_mixlooks.exe test_mixlooks.c || goto :fail )
if not defined FHU_NO_GAME ( %B%\test_mixlooks.exe | findstr /c:"all ok" || goto :fail )
for %%r in (0 1 2) do %CC% -O1 -DPC=pc%%r -c -o %B%\featlan_%%r.o test_featlan.c || goto :fail
%CC% -O1 -o %B%\test_featlan.exe test_featlan.c %B%\featlan_0.o %B%\featlan_1.o %B%\featlan_2.o || goto :fail
%B%\test_featlan.exe | findstr /b /c:"OK:" || goto :fail
for %%r in (0 1 2) do %CC% -O1 -DPC=pc%%r -c -o %B%\movegate_%%r.o test_movegate.c || goto :fail
%CC% -O1 -o %B%\test_movegate.exe test_movegate.c %B%\movegate_0.o %B%\movegate_1.o %B%\movegate_2.o || goto :fail
%B%\test_movegate.exe | findstr /b /c:"OK:" || goto :fail
for %%r in (0 1 2) do %CC% -O1 -DPC=pc%%r -c -o %B%\proplan_%%r.o test_proplan.c || goto :fail
%CC% -O1 -o %B%\test_proplan.exe test_proplan.c %B%\proplan_0.o %B%\proplan_1.o %B%\proplan_2.o || goto :fail
%B%\test_proplan.exe | findstr /b /c:"OK:" || goto :fail
rem propback.c: the fight goes back a few steps
%CC% -O1 -w -o %B%\test_propback.exe test_propback.c || goto :fail
%B%\test_propback.exe | findstr /b /c:"OK:" || goto :fail
%CC% -O1 -w -o %B%\test_keep.exe test_keep.c || goto :fail
%B%\test_keep.exe | findstr /b /c:"OK:" || goto :fail
rem rules.c on three PCs
for %%r in (0 1 2) do %CC% -O1 -w -DPC=pc%%r -DPC_unused=pc_u%%r -c -o %B%\rules_%%r.o test_rules_lan.c || goto :fail
%CC% -O1 -w -o %B%\test_rules_lan.exe test_rules_lan.c %B%\rules_0.o %B%\rules_1.o %B%\rules_2.o || goto :fail
%B%\test_rules_lan.exe | findstr /b /c:"OK:" || goto :fail
%CC% -O1 -w -o %B%\test_lancheck.exe test_lancheck.c || goto :fail
%B%\test_lancheck.exe | findstr /b /c:"OK:" || goto :fail
%CC% -O1 -w -o %B%\test_matchno.exe test_matchno.c || goto :fail
%B%\test_matchno.exe | findstr /b /c:"OK:" || goto :fail
%CC% -O1 -o %B%\test_propturn.exe test_propturn.c || goto :fail
%B%\test_propturn.exe | findstr /b /c:"OK:" || goto :fail
%CC% -O1 -o %B%\test_walls.exe test_walls.c || goto :fail
%B%\test_walls.exe | findstr /b /c:"OK:" || goto :fail
for %%r in (host join) do gcc -I../../sdk -Wall -O1 -DGetTickCount64=fake_ticks -Dfhu_mod_init=init_%%r -c -o %B%\surv_%%r.o ..\..\examples\survival\survival.c || goto :fail
%CC% -O1 -o %B%\test_survival_lan.exe test_survival_lan.c %B%\surv_host.o %B%\surv_join.o || goto :fail
%B%\test_survival_lan.exe | findstr /b /c:"OK:" || goto :fail
for %%r in (host join) do gcc -I../../sdk -Wall -O1 -DGetTickCount64=fake_ticks -DGetAsyncKeyState=fake_keys -Dfhu_mod_init=init_%%r -c -o %B%\ph_%%r.o ..\..\examples\prophunt\prophunt.c || goto :fail
%CC% -O1 -w -o %B%\test_prophunt_lan.exe test_prophunt_lan.c %B%\ph_host.o %B%\ph_join.o || goto :fail
%B%\test_prophunt_lan.exe | findstr /b /c:"OK:" || goto :fail
rem the examples of the modding guide (needs Python)
python test_docs.py | findstr /b /c:"OK:" || goto :fail
python test_modlist_lan.py | findstr /b /c:"OK:" || goto :fail
python test_fighters_lan.py | findstr /b /c:"OK:" || goto :fail
powershell -NoProfile -ExecutionPolicy Bypass -File test_tool_moves.ps1 | findstr /c:"OK:" || goto :fail
powershell -NoProfile -STA -ExecutionPolicy Bypass -File test_tool_looks.ps1 | findstr /c:"OK:" || goto :fail
powershell -NoProfile -STA -ExecutionPolicy Bypass -File test_tool_map.ps1 | findstr /c:"OK:" || goto :fail
if not defined FHU_NO_GAME ( powershell -NoProfile -ExecutionPolicy Bypass -File test_tool_replace.ps1 | findstr /c:"OK:" || goto :fail )
if not defined FHU_NO_GAME ( powershell -NoProfile -STA -ExecutionPolicy Bypass -File test_tool_gear.ps1 | findstr /c:"OK:" || goto :fail )
if not defined FHU_NO_GAME ( powershell -NoProfile -STA -ExecutionPolicy Bypass -File test_tool_movesmore.ps1 | findstr /c:"OK:" || goto :fail )
if not defined FHU_NO_GAME ( powershell -NoProfile -ExecutionPolicy Bypass -File test_tool_timings.ps1 | findstr /c:"OK:" || goto :fail )
if not defined FHU_NO_GAME ( powershell -NoProfile -ExecutionPolicy Bypass -File test_tool_arcade.ps1 | findstr /c:"OK:" || goto :fail )
powershell -NoProfile -STA -ExecutionPolicy Bypass -File test_tool_mods.ps1 | findstr /c:"OK:" || goto :fail
if defined FHU_NO_GAME (echo ALL TESTS PASSED ^(without those that need the game^)) else echo ALL TESTS PASSED
exit /b 0
:fail
echo [ERROR] a test failed
exit /b 1

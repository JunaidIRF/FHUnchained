@echo off
:: For Honor: Unchained (FHU) launcher
:: Starts the game with the flags for playing offline.
:: Works from any drive/folder: it finds the game next to itself or one folder up
:: (this file normally lives in the mod folder, <game>\FHUnchained\).
::
:: Command line flags:
::   /uplaypc:off          - Disables UplayPC facility (no Ubisoft Connect needed)
::   /offlinechat:on       - Enables offline chat mode
::   /mainmenupopups:off   - Disables online popups at main menu
::   /lockfps:0 /padneedsfocus:on /persistentoptions:on
::                         - game.ini's retail "PC experience" flags. This dev exe
::                           otherwise gets the engine addon "/attractmode:on
::                           /lockfps:30" (hard 30 FPS cap). Retail's
::                           /enabledebugshortcuts:off is left out on purpose: it
::                           also disables the tilde console; version.dll patch 20
::                           already disables the Scry hotkey that broke input.
::   /unlockallprogression:on /generateallgearlocally:on
::                         - config for DEV CHEATS > Account > Unlock Progression and
::                           Generate All Gear Locally. Offline the game never applies
::                           them to the player, so version.dll (cheats_tick) does.
::   /noafk                - "Do not kick players for inactivity" (LAN matches/co-op).
::   /chatallscopesavailable:on - typed text chat in every scope (All chat too), not only team.
::                           version.dll keeps it on too; fh_afkkick 1 brings kicks back.
setlocal
set "EXE=scimitar_memtagfinal_x64.exe"
set "FLAGS=/uplaypc:off /offlinechat:on /mainmenupopups:off /lockfps:0 /padneedsfocus:on /persistentoptions:on /unlockallprogression:on /generateallgearlocally:on /noafk /chatallscopesavailable:on"

if exist "%~dp0%EXE%" (
    cd /d "%~dp0"
) else if exist "%~dp0..\%EXE%" (
    cd /d "%~dp0.."
) else (
    echo ERROR: %EXE% not found next to this file or one folder up.
    echo Put this file in the game folder or in ^<game folder^>\FHUnchained.
    echo A Steam install doesn't have it: use the FHU Downloader ^("I have For Honor installed", then Set up^).
    pause
    exit /b 1
)
if not exist "version.dll" (
    echo ERROR: version.dll ^(the offline patch^) is missing from "%CD%".
    pause
    exit /b 1
)

:: The patch only works with game build 70.737 (this exact game exe).
for %%F in ("%EXE%") do if not "%%~zF"=="73517568" (
    echo ERROR: %EXE% is not game build 70.737 ^(size %%~zF^).
    echo Use the FHU Downloader ^("I have For Honor installed", then Set up^).
    pause
    exit /b 1
)
:: ...and its game data (newer Steam builds have another gameobjectpc_01.forge).
for %%F in ("gameobjectpc_01.forge") do if exist "%%~F" if not "%%~zF"=="821277726" (
    echo ERROR: the game data is not build 70.737 ^(gameobjectpc_01.forge size %%~zF^).
    echo Use the FHU Downloader ^("I have For Honor installed", then Set up^):
    echo it downloads only the files that differ.
    pause
    exit /b 1
)

:: A rebuilt proxy staged while the game was running (the loaded DLL is locked).
if exist version.dll.new move /y version.dll.new version.dll >nul && echo Installed updated version.dll.

:: Release packages ship uplay_r2.ini with an all-zero UserId: give this install its own
:: random one on the first start, so two LAN players never share an ID. Saves don't use it.
findstr /c:"00000000-0000-0000-0000-000000000000" uplay_r2.ini >nul 2>&1 && powershell -NoProfile -Command "$f='uplay_r2.ini'; (Get-Content $f) -replace '00000000-0000-0000-0000-000000000000',[guid]::NewGuid().ToString() | Set-Content -Encoding ASCII $f" && echo Created a user ID for this PC.

:: Real gear and hero levels from save\gear.ini in the mod folder (edit it, then restart).
:: Built by OfflineTool.exe (no Python needed); gear_report.txt shows which perks end up
:: active per hero. "start /wait" so the game only starts once the files are written.
:: The mod folder: FHUnchained (or the older localOfflineREA) in the game folder.
set "MOD=%CD%\localOfflineREA\"
if exist "FHUnchained\OfflineTool.exe" set "MOD=%CD%\FHUnchained\"
if exist "%MOD%OfflineTool.exe" start "" /wait "%MOD%OfflineTool.exe" --gen-gear --report "%MOD%gear_report.txt"

echo Starting For Honor: Unchained from "%CD%"...
echo.
echo   Flags: %FLAGS%
echo.
start "" "%EXE%" %FLAGS%
echo Game launched!
echo If the Fox shader server appears when playing, that's normal (offline shader compilation)
echo.
pause

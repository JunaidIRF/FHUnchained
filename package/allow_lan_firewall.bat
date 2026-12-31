@echo off
:: Lets other PCs on your network join matches you host (and lets this PC
:: receive the host's replies when joining). Run once per PC, or again after
:: moving the game folder. Asks for administrator rights.
::
:: What it does, for the game exe in this folder (or one folder up):
::  - removes Windows Firewall BLOCK rules for it (Windows creates these when
::    the "allow access" popup is closed or cancelled; they override allows);
::  - adds one inbound ALLOW rule "For Honor Offline LAN" (TCP+UDP, all
::    network types: Private, Public, Domain).
setlocal
net session >nul 2>&1
if errorlevel 1 (
    echo Asking for administrator rights...
    powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'"
    exit /b
)

set "EXE=scimitar_memtagfinal_x64.exe"
set "GAMEEXE="
if exist "%~dp0%EXE%" (
    set "GAMEEXE=%~dp0%EXE%"
) else if exist "%~dp0..\%EXE%" (
    for %%I in ("%~dp0..\%EXE%") do set "GAMEEXE=%%~fI"
)
if not defined GAMEEXE (
    echo ERROR: %EXE% not found next to this file or one folder up.
    pause
    exit /b 1
)

powershell -NoProfile -ExecutionPolicy Bypass -Command ^
  "$p = '%GAMEEXE%';" ^
  "Get-NetFirewallApplicationFilter | Where-Object { $_.Program -ieq $p } | Get-NetFirewallRule | Where-Object { $_.Action -eq 'Block' } | ForEach-Object { 'Removed block rule: ' + $_.DisplayName + ' (' + $_.Direction + ')'; $_ | Remove-NetFirewallRule };" ^
  "Get-NetFirewallRule -DisplayName 'For Honor Offline LAN' -ErrorAction SilentlyContinue | Remove-NetFirewallRule;" ^
  "New-NetFirewallRule -DisplayName 'For Honor Offline LAN' -Direction Inbound -Program $p -Action Allow -Profile Any | Out-Null;" ^
  "'Allowed incoming connections for ' + $p"
echo.
echo Done. Restart the game if it is running.
pause

# For Honor offline control client (text only, no input simulation).
#   fh.ps1 status | kill
#   fh.ps1 cmd "<console cmd>"    queue console command(s); separate several with ';;'
#   fh.ps1 cmd "<cmd>" -Wait 3000 wait longer before printing new console output
#   fh.ps1 log [n]                last n lines of fh_console.log
param(
    [Parameter(Position = 0, Mandatory = $true)]
    [ValidateSet('kill', 'status', 'cmd', 'log')]
    [string]$Action,
    [Parameter(Position = 1, ValueFromRemainingArguments = $true)]
    [string[]]$Rest,
    [int]$Wait = 1500
)
$ErrorActionPreference = 'Stop'
$GameDir = if ($env:FHU_GAME) { $env:FHU_GAME } else { Split-Path (Split-Path $PSScriptRoot -Parent) -Parent }  # <game>\<repo>\tools -> <game>
$ConLog = Join-Path $GameDir 'fh_console.log'
$CmdFile = Join-Path $GameDir 'fh_cmd.txt'

function Get-Game { Get-Process scimitar_memtagfinal_x64 -ErrorAction SilentlyContinue | Select-Object -First 1 }
function Get-LineCount { if (Test-Path $ConLog) { @(Get-Content $ConLog).Count } else { 0 } }

switch ($Action) {
    'kill' {
        $p = Get-Game
        if ($p) { $p | Stop-Process -Force; 'killed' } else { 'not running' }
    }
    'status' {
        $p = Get-Game
        if ($p) { "running pid=$($p.Id) responding=$($p.Responding)" } else { 'not running' }
    }
    'cmd' {
        if (-not (Get-Game)) { throw 'game not running' }
        $cmds = @(($Rest -join ' ') -split ';;' | ForEach-Object { $_.Trim() } | Where-Object { $_ })
        if (-not $cmds) { throw 'no command given' }
        $before = Get-LineCount
        $t = 0
        while ((Test-Path $CmdFile) -and $t -lt 50) { Start-Sleep -Milliseconds 100; $t++ }
        $tmp = "$CmdFile.tmp"
        [IO.File]::WriteAllLines($tmp, [string[]]$cmds)
        Move-Item $tmp $CmdFile -Force
        Start-Sleep -Milliseconds $Wait
        $all = @(Get-Content $ConLog)
        if ($all.Count -gt $before) { $all[$before..($all.Count - 1)] } else { '(no new console output)' }
    }
    'log' {
        $n = if ($Rest) { [int]$Rest[0] } else { 40 }
        Get-Content $ConLog -Tail $n
    }
}

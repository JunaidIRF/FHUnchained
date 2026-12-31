# Cross-check of the in-game Moves page's timings (src/overlay/overlay_tool.inc) against OfflineTool's Timings panel: the
# same edits on Warden's left light (Attack_LL_Strike, 45627382) must give the same lines in movesets\Warden.txt.
#   1. its link 0 opens one frame later
#   2. add the left heavy's (Attack_LH_Strike, d3748d2b) link 0 (its feint, window 1-12)
#   3. that added link opens one frame later
#   4. add the left heavy's link 1 (opens after the light's end: closes before opens) and try to open it one frame
#      later: refused by both (no line change); then the same link again with the whole move as its window
# OfflineTool is driven by reflection (like test_tool_moves.ps1); the in-game page by key presses in the offline
# preview (build/preview/ov_preview.exe keys=..., writing to OV_MOVESETS). Exit code 0 = the same lines.
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$repo = Split-Path -Parent (Split-Path -Parent $here)
$exe = Join-Path $repo 'build\OfflineTool.exe'
$pv = Join-Path $repo 'build\preview\ov_preview.exe'
$root = Join-Path $here 'tmp_timings'
$db = Join-Path $repo 'data\movedb.json'                 # the file the preview reads
if (Test-Path $root) { Remove-Item -Recurse -Force $root }
New-Item -ItemType Directory -Force (Join-Path $root 'movesets') | Out-Null
New-Item -ItemType Directory -Force (Join-Path $root 'ingame') | Out-Null
Copy-Item $db (Join-Path $root 'movesets\movedb.json')
$fail = 0
function Check($ok, $what) { if ($ok) { "ok    $what" } else { "FAIL  $what"; $script:fail++ } }

# ---- OfflineTool
Add-Type -AssemblyName System.Windows.Forms
$asm = [Reflection.Assembly]::LoadFrom($exe)
$BF = [Reflection.BindingFlags]'Instance,Static,Public,NonPublic'
$paths = $asm.GetType('Paths')
$paths.GetField('Root', $BF).SetValue($null, $root)
$paths.GetField('Game', $BF).SetValue($null, $root)
$mf = [Activator]::CreateInstance($asm.GetType('MainForm'))
$mp = [Activator]::CreateInstance($asm.GetType('MovesPage'))
$T = $asm.GetType('MovesPage')
function F($n) { $T.GetField($n, $BF).GetValue($mp) }
function M($n) { $T.GetMethod($n, $BF) }
(M 'LoadAll').Invoke($mp, @())
(F 'cHero').SelectedItem = 'Warden'
$moves = F 'moves'
$ll = $moves['45627382']; $lh = $moves['d3748d2b']
Check ($ll.Name -eq 'Attack_LL_Strike' -and $lh.Name -eq 'Attack_LH_Strike') 'movedb: Warden left light and left heavy'
$fl = $T.GetField('filling', $BF)
function Ms($frames) { [int][math]::Round($frames * 1000.0 / 30.0) }
function Rows { (M 'ShowTimings').Invoke($mp, @($ll.psobject.BaseObject)); $fl.SetValue($mp, $false); return (F 'tg').Rows }
# 1. link 0 opens one frame later
$r0 = $null; foreach ($r in (Rows)) { if ($r.Tag -isnot [string] -and $r.Tag.StartKey -eq 'move|45627382|link0_start') { $r0 = $r } }
$r0.Cells[2].Value = [string](Ms ($r0.Tag.Start + 1))
# 1b. and closes "off" (in game: Right at the move's end)
$r0 = $null; foreach ($r in (Rows)) { if ($r.Tag -isnot [string] -and $r.Tag.StartKey -eq 'move|45627382|link0_start') { $r0 = $r } }
Check ($r0.Tag.End -eq $ll.D['len']) "link 0 closes at the light's end ($($r0.Tag.End))"
$r0.Cells[3].Value = 'off'
function Add($k, $whole) { $a = New-Object object[] 4; $a[0] = $ll.psobject.BaseObject; $a[1] = $lh.psobject.BaseObject; $a[2] = $k; $a[3] = $whole; (M 'AddLink').Invoke($mp, $a) }
function OpenLater($key) {
    $xr = $null; foreach ($r in (Rows)) { if ($r.Tag -eq $key) { $xr = $r } }
    $st = [int][math]::Round([double]$xr.Cells[2].Value * 30.0 / 1000.0)
    $xr.Cells[2].Value = [string](Ms ($st + 1))
}
function Pending($key) { $p = F 'pending'; if ($p.ContainsKey($key)) { $p[$key].Val } else { $null } }
# 2. + 3. the left heavy's feint link, then it opens one frame later
Add 0 $false
OpenLater 'xlink|45627382|d3748d2b.0'
# 4. link 1: refused window change, then whole move
Add 1 $false
$v1 = Pending 'xlink|45627382|d3748d2b.1'
OpenLater 'xlink|45627382|d3748d2b.1'
Check ((Pending 'xlink|45627382|d3748d2b.1') -eq $v1) "OfflineTool: closes-before-opens refused (value stays '$v1')"
Add 1 $true
(M 'Save').Invoke($mp, @())
$tool = @(Get-Content (Join-Path $root 'movesets\Warden.txt'))

# ---- the in-game page (preview), the same four steps as key presses
$env:OV_MOVESETS = Join-Path $root 'ingame'
$bmp = Join-Path $root 'shot.bmp'
function Pv([string[]]$more) { & $pv $bmp 1920 1080 moves 10 10 hero=Warden move=45627382 @more | Out-Null }
$gf = Join-Path $root 'ingame\Warden.txt'
$nl = @($ll.D['l'] | Where-Object { $_[1] -ne 0 }).Count
Pv @('lvl=5', 'f=0', 'keys=R')                        # row 0 = link 0 opens
Pv @('lvl=5', 'f=1', 'keys=R')                        # row 1 = link 0 closes: past the end = off
Pv @('lvl=6', 'pick=d3748d2b:0', 'keys=E')
Pv @('lvl=5', "f=$(2 * $nl + 1)", 'keys=R')           # after the link rows: each added link, its opens, its closes
Pv @('lvl=6', 'pick=d3748d2b:1', 'keys=E')
$before = Get-Content -Raw $gf
Pv @('lvl=5', "f=$(2 * $nl + 4)", 'keys=R')           # the second added link's opens
Check ((Get-Content -Raw $gf) -eq $before) 'in game: closes-before-opens refused (file unchanged)'
Pv @('lvl=6', 'whole', 'pick=d3748d2b:1', 'keys=E')
Remove-Item Env:\OV_MOVESETS
$game = @(Get-Content $gf)

"OfflineTool:"; $tool | ForEach-Object { "  $_" }
"in game:"; $game | ForEach-Object { "  $_" }
Check ($tool[0] -eq $game[0]) 'same header'
$a1 = @($tool | Select-Object -Skip 1 | Sort-Object); $a2 = @($game | Select-Object -Skip 1 | Sort-Object)
Check ($a1.Count -eq 4) "OfflineTool wrote 4 change lines ($($a1.Count))"
Check (@($a2 | Where-Object { $_ -match '^move 45627382 link0_end 9999 ' }).Count -eq 1) 'in game: closes off = 9999'
Check (($a1 -join "`n") -ceq ($a2 -join "`n")) 'the same lines (order aside)'
Remove-Item -Recurse -Force $root
if ($fail) { "FAILED: $fail check(s)"; exit 1 } else { 'OK: in-game timings match OfflineTool'; exit 0 }

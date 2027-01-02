# The whole-move copy in OfflineTool (Copy from another hero > The whole move) and on the in-game Moves page must write
# the same lines. Start: a Highlander file with an older animation + numbers copy of the same move (a real
# case, tests\unit\data_highlander.txt): Attack_RH_Strike <- Lawbringer Attack_Sprint_Strike_Close; then back to its own.
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$repo = Split-Path -Parent (Split-Path -Parent $here)
$pv = Join-Path $repo 'build\preview\ov_preview.exe'
$root = Join-Path $here 'tmp_replace'
if (Test-Path $root) { Remove-Item -Recurse -Force $root }
New-Item -ItemType Directory -Force (Join-Path $root 'movesets'), (Join-Path $root 'ingame') | Out-Null
Copy-Item (Join-Path $repo 'data\movedb.json') (Join-Path $root 'movesets\movedb.json')
foreach ($d in 'movesets', 'ingame') { Copy-Item (Join-Path $here 'data_highlander.txt') (Join-Path $root "$d\Highlander.txt") }
$fail = 0
function Check($ok, $what) { if ($ok) { "ok    $what" } else { "FAIL  $what"; $script:fail++ } }
function Body($f) { if (Test-Path $f) { @(Get-Content $f | Where-Object { $_ -notmatch '^#' -and $_.Trim() }) } else { @() } }

Add-Type -AssemblyName System.Windows.Forms
$asm = [Reflection.Assembly]::LoadFrom((Join-Path $repo 'build\OfflineTool.exe'))
$BF = [Reflection.BindingFlags]'Instance,Static,Public,NonPublic'
$paths = $asm.GetType('Paths')
$paths.GetField('Root', $BF).SetValue($null, $root); $paths.GetField('Game', $BF).SetValue($null, $root)
$mf = [Activator]::CreateInstance($asm.GetType('MainForm'))
$mp = [Activator]::CreateInstance($asm.GetType('MovesPage')); $T = $asm.GetType('MovesPage')
function F($n) { $T.GetField($n, $BF).GetValue($mp) }
function M($n) { $T.GetMethod($n, $BF) }
(M 'LoadAll').Invoke($mp, @())
(F 'cHero').SelectedItem = 'Highlander'
$moves = F 'moves'; $law = $null; foreach ($h in (F 'heroes')) { if ($h.Name -eq 'Lawbringer') { $law = $h } }
$notes = New-Object 'System.Collections.Generic.List[string]'
$a = New-Object object[] 4; $a[0] = $moves['2b6df5fdf'].psobject.BaseObject; $a[1] = $moves['6098f64f'].psobject.BaseObject; $a[2] = $law.psobject.BaseObject; $a[3] = $notes.psobject.BaseObject
foreach ($x in (M 'PlanReplace').Invoke($mp, $a)) { $x.Apply.Invoke() }
(M 'Save').Invoke($mp, @())
$t = Body (Join-Path $root 'movesets\Highlander.txt')
Check ($t.Count -eq 5 -and @($t | Where-Object { $_ -match '^ability 2c7e156ed ' }).Count -eq 3 -and $t[3] -eq 'copy c0000002b6df5fdf 6098f64f ; Highlander: a private copy of Lawbringer Attack_Sprint_Strike_Close' -and $t[4] -eq 'replace 2b6df5fdf c0000002b6df5fdf ; Highlander: Attack_RH_Strike is the whole move Lawbringer Attack_Sprint_Strike_Close, a private copy') "OfflineTool: the move's old lines go, its ability (other moves use it too) stays, a private copy and the replace line ($($t -join ' / '))"

$env:OV_MOVESETS = Join-Path $root 'ingame'
$bmp = Join-Path $root 'x.bmp'
& $pv $bmp 1920 1080 moves 10 10 hero=Highlander move=2b6df5fdf repl 'src=Lawbringer:6098f64f' 'keys=E' | Out-Null
$g = Body (Join-Path $root 'ingame\Highlander.txt')
Check (($g -join '|') -eq ($t -join '|')) "in game: the same ($($g -join ' / '))"
& $pv $bmp 1920 1080 moves 10 10 hero=Highlander move=2b6df5fdf repl lvl=3 f=0 'keys=E' | Out-Null
Check (((Body (Join-Path $root 'ingame\Highlander.txt')) -join '|') -eq ($t[0..2] -join '|')) 'in game: Its own move removes it'

# the search row: typed, then Enter on the first move found; F1 twice on the page of the heroes = every change of every hero, a copy is kept
$o = & $pv $bmp 1920 1080 moves 10 10 hero=Highlander 'keys=E#EDE' 'text=rh_strike attack'
Check (($o -join ' ') -match 'levels moves 2 ') 'in game: search, Enter, Down, Enter: a move is open'
$before = Get-Content (Join-Path $root 'ingame\Highlander.txt') -Raw
& $pv $bmp 1920 1080 moves 10 10 'keys=FF' | Out-Null
Check (-not (Test-Path (Join-Path $root 'ingame\Highlander.txt')) -and (Get-Content (Join-Path $root 'ingame\before_reset\Highlander.txt') -Raw) -eq $before) 'in game: reset all moves, the old file is kept'
$env:OV_MOVESETS = $null

# OfflineTool: a click on one of the last moves of the running game shows it; reset all
$T = $asm.GetType('MovesPage')      # ($t above is the same name)
$a = New-Object object[] 1; $a[0] = "72ccaafb|1|Me|Attack_CounterSlash_Strike`nd3548f2b|0|Bot|Counter_Active`nend`n"
(M 'FillLast').Invoke($mp, $a); $lv = F 'lastMoves'
Check ($lv.Items.Count -eq 1 -and $lv.Items[0].Tag -eq '72ccaafb') 'OfflineTool: my last moves'
(F 'chkAll').Checked = $true
Check ($lv.Items.Count -eq 2) "and everyone's"
$a[0] = 'd3548f2b'; (M 'ShowMove').Invoke($mp, $a)
Check ((F 'cHero').SelectedItem -eq 'Black Prior' -and (F 'g').CurrentRow.Tag.Id -eq 'd3548f2b' -and -not (F 'chkAttacks').Checked) 'a click shows the move, also of another hero and when it is no attack'
(M 'Fill').Invoke($mp, @()); Check ((F 'g').CurrentRow.Tag.Id -eq 'd3548f2b') 'it stays selected when the list is filled again (Save)'
$before = Get-Content (Join-Path $root 'movesets\Highlander.txt') -Raw
(M 'DropAll').Invoke($mp, @())
Check ((F 'eff').Count -eq 0 -and -not (Test-Path (Join-Path $root 'movesets\Highlander.txt')) -and (Get-Content (Join-Path $root 'movesets\before_reset\Highlander.txt') -Raw) -eq $before) 'OfflineTool: reset all moves, the old file is kept'
if ($fail) { "FAILED: $fail"; exit 1 } else { 'OK: whole-move copy is the same in both tools'; exit 0 }

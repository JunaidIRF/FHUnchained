# Headless test of OfflineTool's newer move tools (tools/offlinetool/MovesMore.cs): private copies, buttons, whole movesets, undo after
# saving, one file for everything, the list of changes, warnings, what follows what. Like test_tool_moves.ps1 (no window, a temporary mod folder).
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path; $repo = Split-Path -Parent (Split-Path -Parent $here)
$root = Join-Path $here 'tmp_tool_more'
if (Test-Path $root) { Remove-Item -Recurse -Force $root }
New-Item -ItemType Directory -Force (Join-Path $root 'movesets') | Out-Null
foreach ($f in 'movedb.json', 'movechains.json') { Copy-Item (Join-Path $repo "data\$f") (Join-Path $root "movesets\$f") }
$fail = 0
function Check($ok, $what) { if ($ok) { "ok    $what" } else { "FAIL  $what"; $script:fail++ } }
Add-Type -AssemblyName System.Windows.Forms
$asm = [Reflection.Assembly]::LoadFrom((Join-Path $repo 'build\OfflineTool.exe'))
$BF = [Reflection.BindingFlags]'Instance,Static,Public,NonPublic'
$asm.GetType('Paths').GetField('Root', $BF).SetValue($null, $root); $asm.GetType('Paths').GetField('Game', $BF).SetValue($null, $root)
$mf = [Activator]::CreateInstance($asm.GetType('MainForm')); $mp = [Activator]::CreateInstance($asm.GetType('MovesPage')); $T = $asm.GetType('MovesPage')
function F($n) { $T.GetField($n, $BF).GetValue($mp) }
function Call($n) { $a = New-Object object[] $args.Count; for ($i = 0; $i -lt $args.Count; $i++) { if ($null -ne $args[$i]) { $a[$i] = $args[$i].psobject.BaseObject } }; , $T.GetMethod($n, $BF).Invoke($mp, $a) }
function Lines($hero) { $p = Join-Path $root "movesets\$hero.txt"; if (Test-Path $p) { @(Get-Content $p | Where-Object { $_ -notmatch '^#' } | ForEach-Object { ($_ -split ' ; ')[0] }) } else { @() } }
function Hero($n) { foreach ($h in (F 'heroes')) { if ($h.Name -eq $n) { return $h } } }
function MoveOf($h, $n) { foreach ($id in (Hero $h).Own) { if ((F 'moves')[$id].Name -eq $n) { return (F 'moves')[$id] } } }
function Fld($k) { foreach ($f in $T.GetField('F', $BF).GetValue($null)) { if ($f.Key -eq $k) { return $f } } }
Call 'LoadAll' | Out-Null
(F 'cHero').SelectedItem = 'Warden'
$rh = MoveOf 'Warden' 'Attack_RH_Strike'; $ken = MoveOf 'Kensei' 'Attack_RH_Strike'; $kick = MoveOf 'Shinobi' 'Attacks_Kick_Dodge_Right_Strike'
$cid = 'c' + $rh.Id.PadLeft(15, '0'); $aid = 'a' + $rh.Id.PadLeft(15, '0')

# every new line: read, written again
foreach ($l in "copy $cid $($ken.Id) chain $($rh.Id) react", "copy $cid $($ken.Id)", "add $($rh.Id) $cid guardbreak 9 18", "add $($rh.Id) $($ken.Id) light_l", 'moveset 430e193f 49b680e6', "replace $($ken.Id) $cid for 430e193f", "voice $($rh.Id) off") {
    $a = New-Object object[] 4; $a[0] = "$l ; a comment"; $ok = $T.GetMethod('ParseLine', $BF).Invoke($null, $a)
    $b = New-Object object[] 2; $b[0] = $a[1]; $b[1] = $a[2]
    Check ($ok -and $T.GetMethod('RawNew', $BF).Invoke($null, $b) -eq $l) "line: $l"
}
foreach ($l in 'copy 123 456', 'add 123 456 nobutton', 'add 123 456 light 5', 'voice 123 loud', "copy $cid") { $a = New-Object object[] 4; $a[0] = $l; $ok = $T.GetMethod('ParseLine', $BF).Invoke($null, $a); Check (-not $ok -and $a[3]) "not a line: $l" }

# a whole move with values of its own, the hero's own follow-ups after it
$notes = New-Object 'System.Collections.Generic.List[string]'
$w = F 'whole'; $w.OwnChains = $true; $w.React = $true; $w.Voice = 'other'
foreach ($s in (Call 'PlanReplace' $rh $ken (Hero 'Kensei') $notes)) { $s.Apply.Invoke() }
Call 'Save' | Out-Null
$l = Lines 'Warden'; "      " + ($l -join ' | ')
Check (($l -contains "copy $cid $($ken.Id) chain $($rh.Id) react") -and ($l -contains "replace $($rh.Id) $cid") -and ($l -contains "voice $cid other") -and $l.Count -eq 3) 'the whole move as a private copy'
# the row's values are the copy's: Kensei's numbers, changed only for the copy
$row = $null; foreach ($r in (F 'g').Rows) { if ($r.Tag.Id -eq $rh.Id) { $row = $r } }
Check ((Call 'Default' $rh (Fld 'damage')) -eq (Call 'Default' $ken (Fld 'damage'))) 'the row shows the other move''s game values'
Call 'SetValue' $rh (Fld 'damage') '41' $false | Out-Null; Call 'ShowCount' | Out-Null
Call 'SetValue' $rh (Fld '~block') '24' $false | Out-Null; Call 'ShowCount' | Out-Null
Call 'Step' (-1) | Out-Null; Check ((F 'pending').Count -eq 1) 'undo: one step that is not saved yet'
Call 'Step' 1 | Out-Null; Check ((F 'pending').Count -eq 2) 'redo it'
Call 'Save' | Out-Null
$l = Lines 'Warden'; "      " + ($l -join ' | ')
$bb = (MoveOf 'Kensei' 'Attack_RH_BadBlocked').Id; $sub = '{0:x}' -f ([Convert]::ToUInt64($cid, 16) -bor (([Convert]::ToUInt64($bb, 16) -band 0x3FFFFFF) -shl 34))
Check (($l -contains "ability $aid damage 41") -and ($l -contains "move $sub length 24") -and -not ($l -match "ability $($ken.Ab) ")) 'its damage and its recovery, not Kensei''s'
# undo after saving, twice, and redo
Call 'Step' (-1) | Out-Null; Check ((Lines 'Warden').Count -eq 3) 'undo after saving'
Call 'Step' (-1) | Out-Null; Check ((Lines 'Warden').Count -eq 0) 'and the one before'
Call 'Step' 1 | Out-Null; Call 'Step' 1 | Out-Null; Check ((Lines 'Warden').Count -eq 5) 'redo both'

$sb = $null; foreach ($x in (Call 'RecsOf' (Call 'Act' $rh))) { if ($x.Name -eq 'Attack_RH_BadBlocked') { $sb = $x } }
$tx = (Call 'Nexts' $sb) | ForEach-Object { "$($_.Button) -> $($_.To)" }; Check (($tx -join '|') -match 'Attack_Chains_Finishers_LH_Strike') "after the blocked copy: the Warden's own follow-ups ($(($tx | Select-Object -First 3) -join ' | '))"

# a button: Shinobi's kick in every dodge
$ins = Call 'WhenMoves' (Hero 'Warden') 1
Check ($ins.Count -eq 5) "the dodges: $($ins.Count)"
Check ((Call 'AddButton' $ins 1 $kick 'guardbreak' $true (-1) (-1)) -eq $null) 'added'; Call 'Save' | Out-Null
$l = Lines 'Warden'; $nc = $l | Where-Object { $_ -match '^copy c0000003f0000001 ' }
Check ($nc -eq "copy c0000003f0000001 $($kick.Id)" -and @($l -match '^add ').Count -eq 5 -and ($l -contains 'add d3749f71 c0000003f0000001 guardbreak 9 18')) 'five dodges, one private copy'
Check ((Call 'UsedButtons' (MoveOf 'Warden' 'Dodge_Right') 'guardbreak').Count -gt 0) "the button was used there: $((Call 'UsedButtons' (MoveOf 'Warden' 'Dodge_Right') 'guardbreak') -join ', ')"
foreach ($h in (F 'heroes')) { if ($h.Part) { continue }; $n = @(0, 1, 2, 3, 4, 5 | ForEach-Object { (Call 'WhenMoves' $h $_).Count }); if ($n -contains 0) { Check ($false) "$($h.Name): standing and every dodge ($($n -join ' '))" } }

# what follows what
$nx = Call 'Nexts' (MoveOf 'Warden' 'Attack_RH_BadBlocked'); $tx = $nx | ForEach-Object { "$($_.Button) -> $($_.To)" }
Check (($tx -join '|') -match 'Heavy attack, top -> Attack_Chains_Finishers_TH_Strike') "after a blocked right heavy: $(($tx | Select-Object -First 5) -join ' | ')"
$nx = Call 'Nexts' (MoveOf 'Warden' 'Dodge_Right'); Check (@($nx | Where-Object { $_.Key }).Count -eq 1) 'and the added button in the dodge'

# the list of changes, warnings
$ch = Call 'Changes'; "      " + (($ch | Select-Object -First 4 | ForEach-Object { "$($_.Hero): $($_.What), $($_.Part): $($_.Old) -> $($_.New)" }) -join ' | ')
$dmg = $ch | Where-Object { $_.Key -eq "ability|$aid|damage" }
Check ($dmg.Hero -eq 'Warden' -and $dmg.New -eq '41' -and $dmg.Old -eq (Call 'Default' $ken (Fld 'damage'))) 'changes: old and new value'
Check (@($ch | Where-Object { -not $_.Hero }).Count -eq 0) 'every change has its hero'
Check ((Call 'Warnings').Count -eq 0) "no warnings: $((Call 'Warnings') -join ' ')"
$k = New-Object 'System.Collections.Generic.List[string]'; $k.Add("repl|$($rh.Id)|src"); Call 'ResetKeys' $k | Out-Null
$l = Lines 'Warden'; Check (-not ($l -match $cid) -and -not ($l -match $aid) -and @($l -match '^add ').Count -eq 5) 'a replaced move taken back: its private copy goes too, the buttons stay'

# another hero's whole moveset: the list is that hero's, a change makes a private copy only for this hero
$S0 = $asm.GetType('MoveSets'); $S0.GetMethod('Put', $BF).Invoke($null, @([object]'# For Honor Unchained moveset')) | Out-Null; Call 'AfterFiles' 'x' | Out-Null
Call 'SetKey' 'set|430e193f|src' '' '49b680e6' $false | Out-Null; Call 'Fill' | Out-Null
$ids = @((F 'g').Rows | ForEach-Object { $_.Tag.Id }); Check (($ids -contains $ken.Id) -and -not ($ids -contains $rh.Id)) "the Warden with Kensei's moveset: the list is Kensei's ($($ids.Count))"
Call 'SetValue' $ken (Fld 'damage') '50' $false | Out-Null; Call 'SetValue' $ken (Fld '~block') '24' $false | Out-Null; Call 'SetValue' $ken (Fld 'speed') '100' $false | Out-Null; Call 'Save' | Out-Null
$l = Lines 'Warden'; $sub2 = 'c{0:x}' -f 0; $sub2 = '{0:x}' -f ([Convert]::ToUInt64('c0000003f0000001', 16) -bor (([Convert]::ToUInt64($bb, 16) -band 0x3FFFFFF) -shl 34))
Check (($l -contains "copy c0000003f0000001 $($ken.Id)") -and ($l -contains "replace $($ken.Id) c0000003f0000001 for 430e193f") -and ($l -contains 'ability a0000003f0000001 damage 50') -and ($l -contains "move $sub2 length 24") -and $l.Count -eq 5) "only for the Warden ($($l -join ' / '))"
Check ((Lines 'Kensei').Count -eq 0 -and (Call 'Warnings').Count -eq 0 -and @((Call 'Changes') | Where-Object { $_.Hero -ne 'Warden' }).Count -eq 0) 'Kensei is as he was; every change is the Warden''s'
$S0.GetMethod('Step', $BF).Invoke($null, @([object](-1))) | Out-Null; Call 'AfterFiles' 'x' | Out-Null; Check ((Lines 'Warden').Count -eq 0) 'undone'
Call 'AddButton' $ins 1 $kick 'guardbreak' $true (-1) (-1) | Out-Null; Call 'Save' | Out-Null; $l = Lines 'Warden'

# one file for everything: out, all gone, in again
$S = $asm.GetType('MoveSets'); $state = $S.GetMethod('State', $BF).Invoke($null, @())
$S.GetMethod('Put', $BF).Invoke($null, @([object]'# For Honor Unchained moveset')) | Out-Null; Check ((Lines 'Warden').Count -eq 0) 'an empty moveset'
$S.GetMethod('Put', $BF).Invoke($null, @([object]$state)) | Out-Null; Check (((Lines 'Warden') -join '|') -eq ($l -join '|')) 'all back from the one file'
$evil = "# file ..\..\evil.txt`nmove 123 length 5`n# file C:\x\movenames_extra.txt`nmove 124 length 5"
$S.GetMethod('Put', $BF).Invoke($null, @([object]$evil)) | Out-Null
Check ((Test-Path (Join-Path $root 'movesets\evil.txt')) -and -not (Test-Path (Join-Path $here 'evil.txt')) -and (Test-Path (Join-Path $root 'movesets\shared.txt'))) 'a file from somebody else only writes into movesets'

# the same in the game (build\preview draws the in-game pages and presses keys): the same lines, and both share one history
$pv = Join-Path $repo 'build\preview\ov_preview.exe'; $bmp = Join-Path $root 'x.bmp'; $ms = Join-Path $root 'movesets'
if (Test-Path $pv) {
    $env:OV_MOVESETS = $ms; $env:FHU_GAME = if ($env:FHU_GAME) { $env:FHU_GAME } else { Split-Path -Parent $repo }
    $S.GetMethod('Put', $BF).Invoke($null, @([object]'# For Honor Unchained moveset')) | Out-Null
    function Body($hero) { $p = Join-Path $ms "$hero.txt"; if (Test-Path $p) { @(Get-Content $p | Where-Object { $_ -notmatch '^#' }) } else { @() } }
    $hi = 0; $sorted = @((F 'heroes') | ForEach-Object { $_.Name }); while ($sorted[$hi] -ne 'Shinobi') { $hi++ }
    $ov = Join-Path $root 'movesets\Warden.txt'
    $o = & $pv $bmp 1920 1080 moves 10 10 hero=Warden f=2 ('keys=EDEE' + ('D' * $hi) + 'EUE#EDDE') 'text=kick_dodge_right_strike'
    $ing = Body 'Warden'
    Check ($ing.Count -eq 6 -and $ing[0] -match "^copy c0000003f0000001 $($kick.Id) ; ") "in game: a move on a button ($($ing.Count) lines: $($ing | Select-Object -First 2))"
    Call 'AfterFiles' 'x' | Out-Null; Call 'Step' (-1) | Out-Null; Check ((Body 'Warden').Count -eq 0) 'OfflineTool undoes what was done in the game'
    Call 'AddButton' (Call 'WhenMoves' (Hero 'Warden') 1) 1 $kick 'guardbreak' $true (-1) (-1) | Out-Null; Call 'Save' | Out-Null
    Check (((Body 'Warden') -join '|') -eq ($ing -join '|')) "the same lines in both ($((Body 'Warden')[1]))"
    $o = & $pv $bmp 1920 1080 moves 10 10 'keys=1E'; Check ((Body 'Warden').Count -eq 0) 'the game undoes what was done in OfflineTool'
    $o = & $pv $bmp 1920 1080 moves 10 10 'keys=1DE'; Check (((Body 'Warden') -join '|') -eq ($ing -join '|')) 'and redoes it'
    $o = & $pv $bmp 1920 1080 moves 10 10 'keys=1DDDEE'; Check (Test-Path (Join-Path $ms 'profiles\Profile 1.txt')) 'in game: saved as a profile'
    & $pv $bmp 1920 1080 moves 10 10 hero=Warden f=1 'keys=EDE' | Out-Null
    Check ((Body 'Warden') -match '^moveset 430e193f ') "in game: a whole moveset ($((Body 'Warden') -match '^moveset'))"
    $o = & $pv $bmp 1920 1080 moves 10 10 'keys=1DDDEDE'; Check (((Body 'Warden') -join '|') -eq ($ing -join '|')) 'in game: the profile is on again'
    & $pv $bmp 1920 1080 moves 10 10 hero=Warden move=Attack_RH_Strike repl "src=Kensei:$($ken.Id)" 'keys=E' | Out-Null
    & $pv $bmp 1920 1080 moves 10 10 hero=Warden move=Attack_RH_Strike 'keys=DRDRDRR' | Out-Null
    $l = Lines 'Warden'; Check (($l -contains "copy $cid $($ken.Id) chain $($rh.Id) react") -and ($l -match "^ability $aid damage ")) "in game: own follow-ups, reactions, damage of the copy ($(($l -match $cid) + ($l -match $aid) -join ' / '))"
    # with another hero's whole moveset: that hero's list, a change only for this one; the same lines as OfflineTool's
    $S.GetMethod('Put', $BF).Invoke($null, @([object]"# file Warden.txt`nmoveset 430e193f 49b680e6")) | Out-Null
    & $pv $bmp 1920 1080 moves 10 10 hero=Warden 'keys=E#EDE' 'text=attack_rh_strike' | Out-Null
    $o = & $pv $bmp 1920 1080 moves 10 10 hero=Warden 'keys=E#EDEDR' 'text=attack_rh_strike attack_rh_strike'
    $l = Lines 'Warden'; $c0 = @($l | Where-Object { $_ -match '^copy c0000003f0000001 ' })
    Check ($c0.Count -eq 1 -and ($l -match '^replace \w+ c0000003f0000001 for 430e193f$') -and @($l -match '^ability a0000003f0000001 damage ').Count -eq 1) "in game: one move of the other moveset, only for the Warden ($($l -join ' / '))"
    $env:OV_MOVESETS = $null
}
if ($fail) { "FAILED: $fail"; exit 1 } else { 'OK: the newer move tools'; exit 0 }

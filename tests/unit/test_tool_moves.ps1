# Headless test of OfflineTool's Moves tab (no window): loads OfflineTool.exe by reflection against a temporary
# mod folder (tests\unit\tmp_tool) with the real movedb.json, then checks the copy-with-animation flow end to end.
#   powershell -NoProfile -ExecutionPolicy Bypass -File tests\unit\test_tool_moves.ps1
# Exit code 0 = all checks passed.
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$repo = Split-Path -Parent (Split-Path -Parent $here)
$exe = Join-Path $repo 'build\OfflineTool.exe'
$root = Join-Path $here 'tmp_tool'
$db = Join-Path $repo 'data\movedb.json'
if (Test-Path $root) { Remove-Item -Recurse -Force $root }
New-Item -ItemType Directory -Force (Join-Path $root 'movesets') | Out-Null
Copy-Item $db (Join-Path $root 'movesets\movedb.json')
$fail = 0
function Check($ok, $what) { if ($ok) { "ok    $what" } else { "FAIL  $what"; $script:fail++ } }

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
$c = F 'cHero'; $g = F 'g'
$c.SelectedItem = 'Warden'
$moves = F 'moves'; $heroes = F 'heroes'
$dst = $moves['d3748d91']
$shu = $null; foreach ($h in $heroes) { if ($h.Name -eq 'Shugoki') { $shu = $h } }
$src = $null; foreach ($id in $shu.Own) { if ($moves[$id].Name -eq 'Attack_TH_Strike') { $src = $moves[$id] } }
Check ($dst.Name -eq 'Attack_TH_Strike' -and $src.Id -eq 'd374942f') 'movedb: Warden and Shugoki top heavy found'

function Plan($d, $s, $anim, $only = $false) {
    $notes = New-Object 'System.Collections.Generic.List[string]'
    $a = New-Object object[] 6; $a[0] = $d.psobject.BaseObject; $a[1] = $s.psobject.BaseObject; $a[2] = $shu.psobject.BaseObject; $a[3] = $notes.psobject.BaseObject; $a[4] = $anim; $a[5] = $only
    $p = (M 'PlanCopy').Invoke($mp, $a)
    foreach ($x in $p) { $x.Apply.Invoke() }
    return $p
}
$file = Join-Path $root 'movesets\Warden.txt'

# 0. fit text (the Copy dialog list): Shugoki TH onto Warden TH
$a0 = New-Object object[] 1; $a0[0] = $shu.psobject.BaseObject
$sg = (M 'GraphsOf').Invoke($mp, $a0)
$a1 = New-Object object[] 1; $a1[0] = $dst.psobject.BaseObject
$dRec = $T.GetMethod('Recoveries', $BF, $null, @($asm.GetType('MovesPage+Mv')), $null).Invoke($mp, $a1)
$tg = New-Object 'System.Collections.Generic.HashSet[string]'
$a4 = New-Object object[] 4; $a4[0] = $src.psobject.BaseObject; $a4[1] = $sg.psobject.BaseObject; $a4[2] = $dRec.psobject.BaseObject; $a4[3] = $tg.psobject.BaseObject
$fit = (M 'Fit').Invoke($mp, $a4)
Check ($fit -match '^recoveries 4/4, windows 0/\d+$') "fit text: $fit"

# 1. copy with the animation: the move + 4 recoveries get anim lines
$p = Plan $dst $src $true
Check (@($p | Where-Object { $_.Text -like '*animation of Shugoki*' }).Count -eq 5) 'plan: 5 animation steps (move + 4 recoveries)'
(M 'Save').Invoke($mp, @())
$anims = @(Get-Content $file | Where-Object { $_ -match '^anim ' })
Check ($anims.Count -eq 5) "file: 5 anim lines ($($anims.Count))"
Check ($anims[0] -match '^anim d3748d91 d374942f ; Warden: Attack_TH_Strike with the animation of Shugoki Attack_TH_Strike$') 'file: anim line format and comment'

# 2. the file reads back with nothing rejected
$a = New-Object object[] 1; $a[0] = $false
(M 'LoadEdits').Invoke($mp, $a)
Check ((F 'badLines') -eq 0) 'reload: 0 bad lines'
Check ((F 'eff')['anim|d3748d91|src'] -eq 'd374942f') 'reload: anim key in effect'

# 3. parser cases (the same rules as the DLL's mv_anim_parse)
$cases = @(@('anim d3748d91 d374942f ; x', $true), @('anim 0xd3748d91 d374942f', $true), @('anim d3748d91 d3748d91', $false),
           @('anim zz 1', $false), @('anim 1', $false), @('animal 1 2 3', $false), @('link 45627382 d3748d2b 0', $true), @('link 45627382 d3748d2b 2 force 1 9', $true), @('link 45627382 zz 0', $false))
foreach ($cs in $cases) {
    $a = New-Object object[] 4; $a[0] = $cs[0]
    $ok = (M 'ParseLine').Invoke($null, $a)
    Check ($ok -eq $cs[1] -and ($ok -or $a[3])) "parse '$($cs[0])' -> $ok"
}

# 4. the name cell shows it
(M 'Fill').Invoke($mp, @())
$row = $null; foreach ($r in $g.Rows) { if ($r.Cells[0].Value -eq 'Attack_TH_Strike') { $row = $r } }
Check ($row -and $row.Cells[0].Style.BackColor.Name -ne '0') 'grid: name cell coloured'

# 5. copy again without the animation: the anim lines go
$p = Plan $dst $src $false
(M 'Save').Invoke($mp, @())
Check (@(Get-Content $file | Where-Object { $_ -match '^anim ' }).Count -eq 0) 'recopy without animation: anim lines removed'

# 6. animation only: 5 anim lines added, every other line (the earlier value edits) unchanged
$before = @(Get-Content $file | Where-Object { $_ -notmatch '^#' -and $_ -notmatch '^anim ' -and $_.Trim() })
$p = Plan $dst $src $true $true
(M 'Save').Invoke($mp, @())
$after = @(Get-Content $file | Where-Object { $_ -notmatch '^#' -and $_ -notmatch '^anim ' -and $_.Trim() })
$an = @(Get-Content $file | Where-Object { $_ -match '^anim ' }).Count
Check ($an -eq 5 -and ($before -join '|') -eq ($after -join '|')) "animation only: $an anim lines, other lines unchanged ($($after.Count))"

# 6b. the whole move: one replace line, the earlier changes of the move and its recoveries go, reads back; undone by a
#     numbers copy; swapping two moves of one hero keeps both lines
function PlanR($d, $s, $h) {
    $notes = New-Object 'System.Collections.Generic.List[string]'
    $a = New-Object object[] 4; $a[0] = $d.psobject.BaseObject; $a[1] = $s.psobject.BaseObject; $a[2] = $h.psobject.BaseObject; $a[3] = $notes.psobject.BaseObject
    (F 'whole').Own = $false                     # the other hero's move itself, without values of its own
    $p = (M 'PlanReplace').Invoke($mp, $a)
    foreach ($x in $p) { $x.Apply.Invoke() }
    return $p
}
$p = PlanR $dst $src $shu
(M 'Save').Invoke($mp, @())
$body = @(Get-Content $file | Where-Object { $_ -notmatch '^#' -and $_.Trim() })
Check ($body[-1] -eq 'replace d3748d91 d374942f ; Warden: Attack_TH_Strike is the whole move Shugoki Attack_TH_Strike') "whole move: line ($($body[-1]))"
Check (@($body | Where-Object { $_ -match '^(anim|move) ' }).Count -eq 0) "whole move: earlier changes of the move gone ($($body.Count) line(s) left)"
$a = New-Object object[] 1; $a[0] = $false
(M 'LoadEdits').Invoke($mp, $a)
Check ((F 'badLines') -eq 0 -and (F 'eff')['repl|d3748d91|src'] -eq 'd374942f') 'whole move: reads back'
(M 'Fill').Invoke($mp, @())
$row = $null; foreach ($r in $g.Rows) { if ($r.Cells[0].Value -eq 'Attack_TH_Strike') { $row = $r } }
Check ($row -and $row.Cells[0].Style.BackColor.Name -ne '0') 'whole move: name cell coloured'
foreach ($cs in @(@('replace 2b6df5fdf 6098f64f ; x', $true), @('replace 12 12', $false), @('replace zz 1', $false), @('replace 1', $false), @('replaced 1 2 3', $false))) {
    $a = New-Object object[] 4; $a[0] = $cs[0]
    $ok = (M 'ParseLine').Invoke($null, $a)
    Check ($ok -eq $cs[1] -and ($ok -or $a[3])) "parse '$($cs[0])' -> $ok"
}
$p = Plan $dst $src $false
(M 'Save').Invoke($mp, @())
Check (@(Get-Content $file | Where-Object { $_ -match '^replace ' }).Count -eq 0) 'numbers copy: the whole-move line goes'
$war = $null; foreach ($h in $heroes) { if ($h.Name -eq 'Warden') { $war = $h } }
$null = PlanR $dst $moves['d3748d2b'] $war; $null = PlanR $moves['d3748d2b'] $dst $war
(M 'Save').Invoke($mp, @())
Check (@(Get-Content $file | Where-Object { $_ -match '^replace ' }).Count -eq 2) 'swap of two moves: both lines'
$p = Plan $dst $src $false; $p = Plan $moves['d3748d2b'] $src $false
(M 'Save').Invoke($mp, @())

# 7. added feint (Feint box on an attack without a feint): Warden left light -> the left heavy's feint link
$F = $T.GetField('F', $BF).GetValue($null); $ff = $null; foreach ($x in $F) { if ($x.Key -eq '~feint') { $ff = $x } }
$ll = $moves['45627382']; $rl = $moves['45627228']; $th = $moves['d3748d91']
function Def($m) { $a = New-Object object[] 2; $a[0] = $m.psobject.BaseObject; $a[1] = $ff; (M 'Default').Invoke($mp, $a) }
function SetF($m, $v) { $a = New-Object object[] 4; $a[0] = $m.psobject.BaseObject; $a[1] = $ff; $a[2] = $v; $a[3] = $false; (M 'SetValue').Invoke($mp, $a) }
function Cur($m) { $a = New-Object object[] 3; $a[0] = $m.psobject.BaseObject; $a[1] = $ff; $a[2] = $false; (M 'CurrentOf').Invoke($mp, $a) }
Check ((Def $ll) -eq '0' -and (Def $th) -eq '1') 'feint: left light can get one (0), top heavy has its own (1)'
$ok = (SetF $ll '1') -and (SetF $rl '1')
(M 'Save').Invoke($mp, @())
$links = @(Get-Content $file | Where-Object { $_ -match '^link ' })
Check ($ok -and $links.Count -eq 2 -and ($links -match '^link 45627382 d3748d2b 0 ; Warden: Attack_LL_Strike can be feinted \(the feint of Attack_LH_Strike\)$') -and
       ($links -match '^link 45627228 d3748d14 0 ')) "feint: 2 link lines (left -> LH, right -> RH): $($links -join ' / ')"
$a = New-Object object[] 1; $a[0] = $false
(M 'LoadEdits').Invoke($mp, $a)
Check ((Cur $ll) -eq '1' -and (F 'badLines') -eq 0) 'feint: reads back as ticked'
(M 'ShowTimings').Invoke($mp, @($ll.psobject.BaseObject))
$tg = F 'tg'; $last = $tg.Rows[$tg.Rows.Count - 1]
Check ($last.Cells[0].Value -eq 'Added feint' -and $last.Cells[1].Value -eq 'Attack_LH_Feint (copied from Attack_LH_Strike, link 0)' -and
       $last.Cells[2].Value -eq '33' -and $last.Cells[3].Value -eq '400') "timings: added feint row ($($last.Cells[1].Value), $($last.Cells[2].Value)-$($last.Cells[3].Value))"
$null = SetF $ll '0'
(M 'Save').Invoke($mp, @())
$links = @(Get-Content $file | Where-Object { $_ -match '^link ' })
Check ($links.Count -eq 1 -and $links[0] -match '^link 45627228 ') 'feint: untick removes only that line'

# 8. copy Shugoki's top heavy (has a feint) onto Warden's left light (none): the copy adds the left heavy's feint
$p = Plan $ll $src $false
Check (@($p | Where-Object { $_.Text -like 'Feint: added (the feint of Attack_LH_Strike*' }).Count -eq 1) 'copy: plan adds a feint'
(M 'Save').Invoke($mp, @())
Check (@(Get-Content $file | Where-Object { $_ -match '^link 45627382 d3748d2b 0 ' }).Count -eq 1) 'copy: feint line written'

# 9. "Add a link": the left light (with its added feint) also gets the left heavy's link 1 -> two lines on one move;
#    its window edited in the Timings panel; Delete removes only that one
$lh = $moves['d3748d2b']
$a = New-Object object[] 4; $a[0] = $ll.psobject.BaseObject; $a[1] = $lh.psobject.BaseObject; $a[2] = 1; $a[3] = $false
(M 'AddLink').Invoke($mp, $a)
(M 'Save').Invoke($mp, @())
$l2 = @(Get-Content $file | Where-Object { $_ -match '^link 45627382 ' })
Check ($l2.Count -eq 2 -and ($l2 -match '^link 45627382 d3748d2b 1 ; Warden: Attack_LL_Strike gets a link to Link To Attack_LH_Recoveries \(copied from Attack_LH_Strike link 1\)$')) "add link: 2 lines on the left light ($($l2 -join ' / '))"
(M 'ShowTimings').Invoke($mp, @($ll.psobject.BaseObject))
$tg = F 'tg'; $xr = $null; foreach ($r in $tg.Rows) { if ($r.Tag -eq 'xlink|45627382|d3748d2b.1') { $xr = $r } }
Check ($xr -ne $null -and $xr.Cells[0].Value -eq 'Added link') 'add link: its own row in Timings'
$fl = $T.GetField('filling', $BF); $fl.SetValue($mp, $false)
$xr.Cells[2].Value = '100'
(M 'Save').Invoke($mp, @())
$l3 = @(Get-Content $file | Where-Object { $_ -match '^link 45627382 d3748d2b 1 ' })
Check ($l3.Count -eq 1 -and $l3[0] -match '^link 45627382 d3748d2b 1 3 \d+ ;') "add link: window edited -> own window ($($l3[0]))"
$a = New-Object object[] 1; $a[0] = 'xlink|45627382|d3748d2b.1'
(M 'RemoveXLink').Invoke($mp, $a)
(M 'Save').Invoke($mp, @())
$l4 = @(Get-Content $file | Where-Object { $_ -match '^link 45627382 ' })
Check ($l4.Count -eq 1 -and $l4[0] -match '^link 45627382 d3748d2b 0 ') 'add link: removed, the feint stays'

# 10. heroes whose heavies have other names: Centurion's right light borrows Attack_RH_Charge's feint; no box on a guardbreak
$c.SelectedItem = 'Centurion'
$cen = $null; foreach ($h in $heroes) { if ($h.Name -eq 'Centurion') { $cen = $h } }
$crl = $null; $cgb = $null
foreach ($id in $cen.Own) { if ($moves[$id].Name -eq 'Attack_RL_Strike') { $crl = $moves[$id] }; if ($moves[$id].Name -eq 'Guardbreak_Attempt') { $cgb = $moves[$id] } }
$a = New-Object object[] 1; $a[0] = $crl.psobject.BaseObject
$ft = (M 'FeintTemplate').Invoke($mp, $a)
Check ($ft.Name -eq 'Attack_RH_Charge' -and (Def $crl) -eq '0' -and (Def $cgb) -eq $null) "other names: Centurion RL -> $($ft.Name); guardbreak has no box"

# 11. smoke test: every hero, every move (attacks and the rest): the grid (Fill shows every field of every row:
#     game value, key, value in effect) and the Timings panel of each move. Any exception fails.
$chkA = F 'chkAttacks'; $chkA.Checked = $false
$err = 0; $rows = 0; $boxes = 0
$mDef = M 'Default'; $mTim = M 'ShowTimings'
foreach ($h in $heroes) {
    try {
        $c.SelectedItem = $h.Name
        foreach ($r in $g.Rows) {
            $rows++
            $a = New-Object object[] 2; $a[0] = $r.Tag; $a[1] = $ff
            if ($mDef.Invoke($mp, $a) -eq '0') { $boxes++ }
            $mTim.Invoke($mp, @($r.Tag))
        }
    } catch { $err++; "  error in $($h.Name): $($_.Exception.InnerException.Message)" }
}
Check ($err -eq 0 -and $rows -gt 10000) "smoke: $($heroes.Count) heroes, $rows moves, $boxes feint boxes, $err error(s)"

Remove-Item -Recurse -Force $root
if ($fail) { "FAILED: $fail check(s)"; exit 1 } else { 'OK: tool moves test passed'; exit 0 }

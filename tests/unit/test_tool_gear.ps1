# test_tool_gear.ps1: the gear generator with more than one piece of a part (pieces = n) and OfflineTool's Gear tab, on a throwaway folder.
# Needs the installed mod next to the repo (its analysis folder).
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$data = Join-Path (Split-Path -Parent $repo) 'FHUnchained\analysis'
$tmp = Join-Path $env:TEMP ("fhu_gear_" + $PID)
New-Item -ItemType Directory -Force "$tmp\g\m\save", "$tmp\g\m\analysis" | Out-Null
$bad = 0
function Ck($ok, $what) { if ($ok) { "PASS  $what" } else { "FAIL  $what"; $script:bad++ } }
try {
    $m = "$tmp\g\m"; $ini = "$m\save\gear.ini"
    Copy-Item "$data\catalog.json.dat", "$data\settings_public.json.dat", "$data\default_looks.json" "$m\analysis"
    $a = [Reflection.Assembly]::LoadFile("$repo\build\OfflineTool.exe")
    $f = [Reflection.BindingFlags]'Instance,Static,Public,NonPublic'
    $a.GetType('Paths').GetField('Root', $f).SetValue($null, $m); $a.GetType('Paths').GetField('Game', $f).SetValue($null, "$tmp\g")
    $gen = $a.GetType('GearGen').GetMethod('Run', $f)
    function Gen($text) {
        [IO.File]::WriteAllText($ini, $text)
        $r = $a.GetType('GearGen').GetField('log', $f).GetValue($null); [void]$r.Clear()
        $code = $gen.Invoke($null, @([string]$m, [string[]]@('--report', "$m\gear_report.txt")))
        if ($code) { throw "generator: $r" }
        ,@([IO.File]::ReadAllLines("$m\gear_items.json") | Where-Object { $_ -match '0000b6e3' } | ForEach-Object { $_ | ConvertFrom-Json })
    }
    $one = Gen "[all]`r`nenabled=0`r`n[Raider]`r`nenabled=1`r`n"
    Ck ($one.Count -eq 6 -and -not ($one | Where-Object { $_.id -notmatch '-0000-000000000000$' })) 'not set: one of each part, with the ids they always had'
    $rep1 = (Get-Content "$m\gear_report.txt")[1]
    $many = Gen "[all]`r`nenabled=0`r`n[Raider]`r`nenabled=1`r`npieces=3`r`nhelm.pieces=5`r`nweapon1.pieces=1`r`nhelm.2.look=7`r`nhelm.3.perks=1,4`r`nhelm.4.rarity=Epic`r`nhelm.5.gearlevel=27`r`nchest.level=3`r`n"
    Ck ($many.Count -eq 5 + 1 + 4 * 3) 'pieces=3, helm.pieces=5, weapon1.pieces=1'
    Ck (($many.id | Sort-Object -Unique).Count -eq $many.Count) 'every piece has its own id'
    $first = $many | Where-Object { $_.id -match '-0000-000000000000$' }
    $same = 0; foreach ($p in $one) { $q = $first | Where-Object { $_.id -eq $p.id }; if (($q | ConvertTo-Json -Depth 9) -eq ($p | ConvertTo-Json -Depth 9)) { $same++ } }
    Ck ($same -eq 5) 'the first ones are as before (but the chest, which has its own level)'
    $rep = Get-Content "$m\gear_report.txt"
    Ck (($rep[1] -replace '\d+ \(\d+\)', '') -eq ($rep1 -replace '\d+ \(\d+\)', '') -and $rep[1] -notmatch '\(\d{4,}\)') 'only one piece of each part counts for the perks'
    Ck ([bool]($rep -match 'helm\.2 .* look 7/')) 'helm.2.look'
    Ck ([bool]($rep -match 'helm\.3 .* look 3/.* perks 1:\d+ 4:\d+')) 'helm.3.perks, and the look of its number'
    Ck ([bool]($rep -match 'helm\.4 +Epic')) 'helm.4.rarity'
    Ck ([bool]($rep -match 'helm\.5 +Legendary +level 2 ')) 'helm.5.gearlevel'
    Ck (@($rep -match 'chest\S* +Legendary +level 3 ').Count -eq 3) 'chest.level goes for all three'
    $top = Gen "[all]`r`nenabled=0`r`npieces=99`r`n[Raider]`r`nenabled=1`r`n"
    Ck ($top.Count -eq 180) 'the [all] value, 30 at the most'

    # the Gear tab
    [void](Gen "[all]`r`nenabled=0`r`n[Raider]`r`nenabled=1`r`nhelm.pieces=3`r`nhelm.3.look=12`r`n")
    $main = [Activator]::CreateInstance($a.GetType('MainForm'), $true)
    $main.GetType().GetField('rbNext', $f).GetValue($main).Checked = $true      # files only: never talks to a game
    $tabs = $main.Controls | Where-Object { $_ -is [Windows.Forms.TabControl] }
    $p = $tabs.TabPages | Where-Object { $_.GetType().Name -eq 'GearPage' }
    $get = { param($n) $p.GetType().GetField($n, $f).GetValue($p) }
    $lst = & $get 'lst'; $grid = & $get 'grid'; $rg = & $get 'reportGrid'
    for ($i = 1; $i -lt $lst.Items.Count; $i++) { if ($lst.Items[$i].ToString() -eq 'Raider') { $lst.SelectedIndex = $i } }
    Ck ($grid.Rows.Count -eq 8 -and $grid.Rows[2].Cells[0].Value -eq 'Helm 3' -and $grid.Rows[2].Cells[5].Value -eq '12' -and $grid.Rows[0].Cells[7].Value -eq '3') 'a row for every piece'
    Ck ($rg.Rows.Count -eq 8) 'the made gear shows them too'
    $before = [IO.File]::ReadAllText($ini)
    $grid.Rows[1].Cells[6].Value = '2,5'; $grid.Rows[3].Cells[7].Value = '2'
    $p.GetType().GetMethod('WriteHero', $f).Invoke($p, $null)
    $t = [IO.File]::ReadAllText($ini)
    Ck ($t -match '(?m)^helm\.2\.perks ?= ?2,5' -and $t -match '(?m)^chest\.pieces ?= ?2' -and $t -match '(?m)^helm\.3\.look ?= ?12' -and $t -match '(?m)^helm\.pieces ?= ?3' -and $t -notmatch 'helm\.2\.pieces') 'Apply writes them'
    $p.GetType().GetMethod('LoadHero', $f).Invoke($p, $null)
    Ck ($grid.Rows.Count -eq 9 -and $grid.Rows[4].Cells[0].Value -eq 'Chest 2') 'two chests: one row more'
    if ($env:FHU_SHOT) {
        $main.Width = 1120; $main.Height = 900; $tabs.SelectedTab = $p; $main.Show(); [Windows.Forms.Application]::DoEvents()
        $b = New-Object Drawing.Bitmap 1120, 900; $main.DrawToBitmap($b, (New-Object Drawing.Rectangle 0, 0, 1120, 900)); $b.Save($env:FHU_SHOT)
        $right = ($p.Controls | Where-Object { $_ -is [Windows.Forms.Panel] -and $_.AutoScroll }); $right.AutoScrollPosition = New-Object Drawing.Point 0, 480; [Windows.Forms.Application]::DoEvents()
        $main.DrawToBitmap($b, (New-Object Drawing.Rectangle 0, 0, 1120, 900)); $b.Save($env:FHU_SHOT + '2.png'); $main.Close()
    }
} catch { "FAIL  $($_.Exception.Message)  $($_.InvocationInfo.PositionMessage)"; $bad++
} finally { Remove-Item -Recurse -Force $tmp -ErrorAction SilentlyContinue }
if ($bad) { "$bad FAILED"; exit 1 } else { 'OK: gear pieces'; exit 0 }

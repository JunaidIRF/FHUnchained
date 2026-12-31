# OfflineTool's window that chooses modifiers (ModChooser.cs), in the arcade tab (with Auto) and in the Modifiers tab, and that tab's lines for many rows and "Not in story / arcade".
# The windows are opened and used by a timer, nothing of the game is touched. With -Pictures <folder> they are also drawn into pictures.
param([string]$Pictures = '')
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$repo = Split-Path -Parent (Split-Path -Parent $here)
$root = Join-Path $here 'tmp_tool_mods'
if (Test-Path $root) { Remove-Item -Recurse -Force $root }
New-Item -ItemType Directory -Force (Join-Path $root 'tools'), (Join-Path $root 'custom_arcade') | Out-Null
Copy-Item (Join-Path $repo 'data\arcade_builder_data.js') (Join-Path $root 'tools\arcade_builder_data.js')
$script:fail = 0
function Check($ok, $what) { if ($ok) { "ok    $what" } else { "FAIL  $what"; $script:fail++ } }
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
$asm = [Reflection.Assembly]::LoadFrom((Join-Path $repo 'build\OfflineTool.exe'))
$BF = [Reflection.BindingFlags]'Instance,Static,Public,NonPublic'
$paths = $asm.GetType('Paths')
foreach ($n in 'Root', 'Game') { $paths.GetField($n, $BF).SetValue($null, $root) }
$null = [Activator]::CreateInstance($asm.GetType('MainForm'))
$ini = Join-Path $root 'offline.ini'
$iniOf = $paths.GetMember('OfflineIni', $BF)[0]
if ($iniOf -is [Reflection.FieldInfo] -and -not $iniOf.IsInitOnly -and -not $iniOf.IsLiteral) { $iniOf.SetValue($null, $ini) }
function Get-IniPath { if ($iniOf -is [Reflection.FieldInfo]) { $iniOf.GetValue($null) } else { $iniOf.GetValue($null, $null) } }
if (-not (Get-IniPath).StartsWith($root)) { throw "offline.ini is not the test's: $(Get-IniPath)" }

# opens a window by calling $open; $use gets the window, then it is closed with OK
$script:err = ''
function Use-Window([scriptblock]$open, [scriptblock]$use) {
    $script:use = $use; $script:timer = New-Object System.Windows.Forms.Timer; $timer.Interval = 150
    $timer.add_Tick({
        $f = [System.Windows.Forms.Application]::OpenForms | Where-Object { $_.GetType().Name -eq 'ModChooser' } | Select-Object -First 1
        if (-not $f) { return }
        $script:timer.Stop()
        try { & $script:use $f } catch { $script:err = "$_" }
        $f.DialogResult = 'OK'
    })
    $timer.Start(); & $open; $timer.Stop()
    if ($script:err) { throw $script:err }
}
function Item($f, $title) { foreach ($r in $f.Grid.Rows) { if ($r.Tag.Title -eq $title) { return $r.Tag } } }
function Choose($f, [int[]]$rows) { $f.Grid.ClearSelection(); foreach ($i in $rows) { $f.Grid.Rows[$i].Selected = $true } }
function Press($f, $text) { foreach ($c in $f.Controls) { foreach ($b in $c.Controls) { if ($b -is [System.Windows.Forms.Button] -and $b.Text -eq $text) { $b.PerformClick(); return } } }; throw "no button $text" }
function Picture($f, $name) { if ($Pictures) { [System.Windows.Forms.Application]::DoEvents(); $b = New-Object Drawing.Bitmap $f.Width, $f.Height; $f.DrawToBitmap($b, (New-Object Drawing.Rectangle 0, 0, $f.Width, $f.Height)); $b.Save((Join-Path $Pictures $name)) } }

# ---- the arcade tab: "id" or "id@level"
$T = $asm.GetType('ArcadePage'); $ap = [Activator]::CreateInstance($T); $edit = $T.GetMethod('EditMods', $BF)
$list = [System.Collections.Generic.List[string]]::new()
$script:ids = @()
Use-Window { $script:r = $edit.Invoke($ap, @('Your modifiers', $list)) } {
    param($f)
    Choose $f @(0, 1, 2); Press $f 'III'
    Choose $f @(4); Press $f 'Tick'
    $script:ids = 0, 1, 2, 4 | ForEach-Object { $f.Grid.Rows[$_].Tag.Id }
    Picture $f 'arcade.png'
}
Check ($script:r -and ($list -join ' ') -eq "$($ids[0])@3 $($ids[1])@3 $($ids[2])@3 $($ids[3])") 'arcade: a strength for three rows at once also ticks them; a tick alone is Auto'
Use-Window { $null = $edit.Invoke($ap, @('Your modifiers', $list)) } {
    param($f)
    $script:first = ($f.Grid.Rows[0].Tag.On -and $f.Grid.Rows[3].Tag.On -and -not $f.Grid.Rows[4].Tag.On)
    $f.ChooseKind('Drawback'); $script:kind = @($f.Chosen() | Where-Object { $_.Kind -ne 'Drawback' }).Count -eq 0 -and $f.Chosen().Count -gt 3
    Choose $f @(0); Press $f 'Untick'
    $f.Search = 'fire'; $script:found = $f.Grid.Rows.Count; $f.Search = ''
}
Check ($first) 'arcade: opened again, the ticked ones are on top'
Check ($kind) 'arcade: a whole kind can be chosen'
Check ($found -gt 0 -and $found -lt 20) "arcade: the search finds $found with 'fire'"
Check ($list.Count -eq 3 -and $list -notcontains "$($ids[0])@3") 'arcade: one taken off, the others are as they were'
Use-Window { $null = $edit.Invoke($ap, @('Your modifiers', $list)) } { param($f) Press $f 'All'; Press $f 'I'; $script:total = $f.Grid.Rows.Count; $script:n = @($f.Picked).Count }
Check ($n -eq [Math]::Min(40, $total) -and $list.Count -eq $n) "arcade: all at once ($n of $total, at most 40)"

# ---- the Modifiers tab
$M = $asm.GetType('ModsPage'); $mp = [Activator]::CreateInstance($M)
$host1 = New-Object System.Windows.Forms.Form; $host1.ClientSize = New-Object Drawing.Size 1100, 600; $tc = New-Object System.Windows.Forms.TabControl; $tc.Dock = 'Fill'; $tc.TabPages.Add($mp); $host1.Controls.Add($tc)
$host1.StartPosition = 'Manual'; $host1.Location = New-Object Drawing.Point -5000, -5000; $host1.ShowInTaskbar = $false; $host1.Show()
$g = $M.GetField('g', $BF).GetValue($mp); $many = $M.GetMethod('ChooseMany', $BF); $setRows = $M.GetMethod('SetRows', $BF)
function Rows { $o = @(); foreach ($r in $g.Rows) { if (-not $r.IsNewRow) { $o += "$($r.Cells[0].Value)|$($r.Cells[1].Value)|$($r.Cells[2].Value)|$($r.Cells[3].Value)|$($r.Cells[4].Value)" } }; return $o }
Use-Window { $null = $many.Invoke($mp, @()) } {
    param($f)
    $script:noAuto = -not $f.Grid.Columns[3].Visible
    Choose $f @(0, 1); Press $f 'II'; Choose $f @(2); Press $f 'Tick'
    $script:t = 0..2 | ForEach-Object { $f.Grid.Rows[$_].Tag.Title }
    Picture $f 'modifiers.png'
}
$r = @(Rows)
Check ($noAuto -and $r.Count -eq 3 -and $r[0] -eq "$($t[0])|2|Everyone||False" -and $r[2] -eq "$($t[2])|1|Everyone||False") 'tab: three chosen for everyone (no Auto here)'
$null = $g.Rows.Add($t[0], '3', 'Bots', '', $true)
Use-Window { $null = $many.Invoke($mp, @()) } { param($f) $script:lv = (Item $f $t[0]).Level; Choose $f @(1); $script:was = $f.Grid.Rows[1].Tag.Title; Press $f 'Untick' }
$r = @(Rows)
Check ($lv -eq 2 -and $r.Count -eq 3 -and @($r | Where-Object { $_ -eq "$($t[0])|3|Bots||True" }).Count -eq 1 -and @($r | Where-Object { $_ -like "$($t[1])|*" }).Count -eq 0) "tab: everyone's changed, the bots' row untouched"
$g.ClearSelection(); $g.Rows[0].Cells[0].Selected = $true; $g.Rows[1].Cells[0].Selected = $true
$null = $setRows.Invoke($mp, @(1, '3')); $null = $setRows.Invoke($mp, @(2, 'Players'))
Check (@(Rows | Where-Object { $_ -like '*|3|Players|*' }).Count -eq 2) 'tab: level and For for two rows at once'
$chk = $M.GetField('chkStory', $BF).GetValue($mp)
Check ($chk.Checked) 'tab: "Not in story / arcade" is on by default'
$chk.Checked = $false; $a = (Get-Content -Raw $ini) -match 'nostory=0'; $chk.Checked = $true; $b = (Get-Content -Raw $ini) -match 'nostory=1'
Check ($a -and $b) 'tab: it is written to offline.ini'
if ($Pictures) { $b = New-Object Drawing.Bitmap $host1.Width, $host1.Height; $host1.DrawToBitmap($b, (New-Object Drawing.Rectangle 0, 0, $host1.Width, $host1.Height)); $b.Save((Join-Path $Pictures 'tab.png')) }
$host1.Close()
# ---- Settings > Save writes offline.ini anew: what it doesn't know stays
Set-Content -Encoding ascii $ini "[hud]`r`nmovelog=2`r`nall_modifiers=1`r`n[emotes]`r`nenemies=1`r`n[mods]`r`nnostory=0`r`nselfmods=1`r`n[looks]`r`nmixed_armor=1`r`n"
$S = $asm.GetType('SettingsPage'); $sp = [Activator]::CreateInstance($S)
$null = $S.GetMethod('Load', $BF, $null, [Type[]]@(), $null).Invoke($sp, @()); $null = $S.GetMethod('Save', $BF, $null, [Type[]]@(), $null).Invoke($sp, @())
$x = Get-Content -Raw $ini
Check ($x -match 'fast_cloth=' -and @('movelog=2', 'all_modifiers=1', 'enemies=1', 'nostory=0', 'selfmods=1', 'mixed_armor=1' | Where-Object { @([regex]::Matches($x, "(?m)^$_\r?$")).Count -ne 1 }).Count -eq 0) 'settings: lines of others stay in offline.ini, each once'
Remove-Item -Recurse -Force $root
if ($script:fail) { "$($script:fail) FAILED"; exit 1 }
'OK: the modifier chooser'

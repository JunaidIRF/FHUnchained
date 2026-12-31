# test_tool_map.ps1: OfflineTool's Map editor tab on a throwaway folder: a layout is read, changed with the mouse, by typing, copied, undone and saved in the form fh_prop load takes; what the game
# writes about a running match is shown. A picture of the tab: build\tests\tool_map.png
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$tmp = Join-Path $env:TEMP ("fhu_map_" + $PID)
New-Item -ItemType Directory -Force "$tmp\g\m\save", "$tmp\g\m\maps" | Out-Null
$bad = 0
function Ck($ok, $what) { if ($ok) { "PASS  $what" } else { "FAIL  $what"; $script:bad++ } }
try {
    $m = "$tmp\g\m"
    [IO.File]::WriteAllText("$m\maps\camp.txt", "# objects`nGEN_PRO_K_BarrelStack_01A 10.000 20.000 3.000 0.0 1.000 1`nGEN_STR_K_Fence4m_01A 14.500 20.000 3.000 90.0 2.000 0`n")
    [IO.File]::WriteAllText("$m\maps\_running.txt", "end`n")
    [IO.File]::WriteAllText("$m\offline.ini", "")
    $a = [Reflection.Assembly]::LoadFile("$repo\build\OfflineTool.exe")
    $f = [Reflection.BindingFlags]'Instance,Static,Public,NonPublic'
    $a.GetType('Paths').GetField('Root', $f).SetValue($null, $m); $a.GetType('Paths').GetField('Game', $f).SetValue($null, "$tmp\g")
    $main = [Activator]::CreateInstance($a.GetType('MainForm'), $true)
    $main.GetType().GetField('rbNext', $f).GetValue($main).Checked = $true
    $tabs = $main.Controls | Where-Object { $_ -is [Windows.Forms.TabControl] }
    $p = $tabs.TabPages | Where-Object { $_.GetType().Name -eq 'MapPage' }; $tabs.SelectedTab = $p
    $main.ShowInTaskbar = $false; $main.StartPosition = 'Manual'; $main.Location = New-Object Drawing.Point(-4000, -4000); $main.Show()
    $get = { param($n) , $p.GetType().GetField($n, $f).GetValue($p) }
    function Do-It($n) { $v = New-Object 'object[]' $args.Count; for ($i = 0; $i -lt $v.Count; $i++) { $v[$i] = if ($args[$i] -is [string]) { [string]$args[$i] } else { $args[$i].PSObject.BaseObject } }; [void]$p.GetType().GetMethod($n, $f).Invoke($p, $v) }
    $c = & $get 'cLayout'; $o = & $get 'objs'; $g = & $get 'grid'; $map = & $get 'map'; $names = & $get 'lNames'
    Ck ($names.Items.Count -gt 3000) "the names of the objects are in the program ($($names.Items.Count))"
    $cg = & $get 'cGroup'; $cg.SelectedIndex = 6; $traps = @($names.Items); $cg.SelectedIndex = 7; $ladders = @($names.Items); $cg.SelectedIndex = 9; $exp = @($names.Items); $cg.SelectedIndex = 0
    Ck ($traps.Count -eq 13 -and @($traps | Where-Object { $_ -match 'Spike' }).Count -eq 9 -and $ladders.Count -eq 8) "traps and ladders are only those that work as on the maps ($($traps.Count), $($ladders.Count))"
    Ck ($exp.Count -gt 100 -and @($exp | Where-Object { $_ -match 'BreakableIce' }).Count -gt 0 -and $exp -contains 'GP_INT_Lever' -and -not ($exp | Where-Object { $traps -contains $_ })) "the others are experimental ($($exp.Count))"
    Ck ($c.Items.Contains('camp') -and -not $c.Items.Contains('_running')) 'the layouts are listed'
    $c.SelectedItem = 'camp'
    Ck ($o.Count -eq 2 -and $g.Rows.Count -eq 2 -and $o[1].Size -eq 2 -and $o[1].Kind -eq 0 -and $o[0].Kind -eq 1) 'a layout is read'
    $pt = $p.GetType().GetMethod('P', $f).Invoke($p, [object[]]([single]10, [single]20)); $z = $p.GetType().GetField('zoom', $f).GetValue($p)
    $mouse = { param($x, $y, $b, $n, $w) New-Object Windows.Forms.MouseEventArgs($b, $n, [int]$x, [int]$y, $w) }
    Do-It MapDown $map (& $mouse $pt.X $pt.Y Left 1 0); Do-It MapMove $map (& $mouse ($pt.X + 3 * $z) $pt.Y Left 1 0); Do-It MapUp $map (& $mouse ($pt.X + 3 * $z) $pt.Y Left 1 0)
    Ck ([Math]::Abs($o[0].X - 13) -lt 0.2 -and $o[0].Y -eq 20) "dragged 3 m to the east ($($o[0].X))"
    $pt = $p.GetType().GetMethod('P', $f).Invoke($p, [object[]]([single]$o[0].X, [single]20)); Do-It MapWheel $map (& $mouse $pt.X $pt.Y None 0 120)
    Ck ($o[0].Heading -eq 15) 'the wheel turns it'
    Do-It Undo; Do-It Undo
    Ck ($o[0].X -eq 10 -and $o[0].Heading -eq 0) 'undone twice'
    $g.Rows[1].Cells[3].Value = '4.25'; Do-It Edited 1 3
    Ck ($o[1].Z -eq 4.25) 'a height typed into the list'
    (& $get 'tFind').Text = 'crate damaged'
    Ck ($names.Items.Count -gt 0 -and $names.Items[0] -like '*Crate*') 'search with two words'
    Do-It AddObject ([single]12) ([single]24)
    Ck ($o.Count -eq 3 -and $o[2].Name -like '*Crate*' -and $o[2].Z -eq 3) 'one is added, as high as its neighbour'
    $b = New-Object Drawing.Bitmap($main.Width, $main.Height); $main.DrawToBitmap($b, (New-Object Drawing.Rectangle(0, 0, $main.Width, $main.Height)))
    New-Item -ItemType Directory -Force "$repo\build\tests" | Out-Null; $b.Save("$repo\build\tests\tool_map.png")
    (& $get 'tFind').Text = 'GP_INT_S_SpikeWall_2m'; Do-It AddObject ([single]16) ([single]24)
    Ck ($o[3].Kind -eq 2 -and $g.Rows[3].Cells[6].Value -eq 'Spikes') 'spikes are spikes by themselves'
    $g.Rows[3].Cells[6].Value = 'Fire'
    Ck ($o[3].Kind -eq 3) 'what it does is changed in the list'
    $g.Rows[3].Cells[7].Value = '30'; Do-It Edited 3 7; Ck ($o[3].Back -eq 30 -and $o[3].Line().EndsWith(' 3 30.0 0.0')) 'tilted'; Do-It Undo
    $g.Rows[3].Cells[6].Value = 'Wall'; Ck ($o[3].Kind -eq 4 -and $o[3].Line().EndsWith(' 4')) 'also to a wall'; Do-It Undo
    Do-It Undo; Do-It Undo; $g.Rows[2].Selected = $true
    Do-It Copy; Ck ($o.Count -eq 4 -and $o[3].X -eq 13) 'copied'
    Do-It Remove; Ck ($o.Count -eq 3) 'the copy is removed again'
    Do-It Save $false
    $l = @(Get-Content "$m\maps\camp.txt")
    Ck ($l.Count -eq 4 -and $l[1] -eq 'GEN_PRO_K_BarrelStack_01A 10.000 20.000 3.000 0.0 1.000 1' -and $l[2] -eq 'GEN_STR_K_Fence4m_01A 14.500 20.000 4.250 90.0 2.000 0') 'saved as fh_prop load reads it'
    $c.SelectedIndex = 0
    Do-It Take "start 0.00 0.00 1.00`nstart 60.00 40.00 1.00`nfighter 5.00 5.00 1.00 1 1 90`nfighter 9.00 9.00 1.00 0 0 180`nobject 7 GEN_PRO_K_BarrelStack_01A 8.000 8.000 1.000 45.0 1.500 1 -0.50 -0.50 0.50 0.50`nend"
    Ck ($o.Count -eq 1 -and $o[0].Num -eq 7 -and $o[0].Size -eq 1.5 -and $o[0].Box[2] -eq 0.5 -and (& $get 'fighters').Count -eq 2) 'the running match: objects, fighters, start places'
    Do-It Take "object 7 GEN"
    Ck ($o.Count -eq 1) 'a half-written file changes nothing'
    $main.Close()
} finally { Remove-Item -Recurse -Force $tmp -ErrorAction SilentlyContinue }
if ($bad) { "$bad FAILED"; exit 1 } else { 'OK: Map editor tab'; exit 0 }

# test_tool_looks.ps1: OfflineTool's Mixed looks tab on a throwaway folder: the list loads, a pick and "normal" write
# mixed_looks.ini, and saving the Settings tab keeps [looks] mixed_armor.
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$tmp = Join-Path $env:TEMP ("fhu_looks_" + $PID)
New-Item -ItemType Directory -Force "$tmp\g\m\save" | Out-Null
$bad = 0
function Ck($ok, $what) { if ($ok) { "PASS  $what" } else { "FAIL  $what"; $script:bad++ } }
try {
    $m = "$tmp\g\m"
    [IO.File]::WriteAllText("$m\gear_heroes.txt", "7|KnightChampion|Warden|x|1`n22|SamuraiChampion|Kensei|x|0`n")
    [IO.File]::WriteAllText("$m\looks_list.txt", "KnightChampion|helm|11|Iron|1`nKnightChampion|chest|12|Iron|1`nSamuraiChampion|helm|21|Silk|1`nSamuraiChampion|helm|22|Bone|1`nSamuraiChampion|chest|23||1`nSamuraiChampion|slots|Blade|Hilt|Pommel|`nSamuraiChampion|weapon|41|Nodachi|1|0|42|43`nSamuraiChampion|weapon1|41|NBlade|1|0`nSamuraiChampion|weapon2|42|NHilt|1|0`nSamuraiChampion|weapon3|43|NPommel|1|0`nKnightChampion|weapon1|31|WBlade|1|0`n")
    [IO.File]::WriteAllText("$m\offline.ini", "[lan]`r`nip=`r`n[looks]`r`nmixed_armor=1`r`n")
    $a = [Reflection.Assembly]::LoadFile("$repo\build\OfflineTool.exe")
    $f = [Reflection.BindingFlags]'Instance,Static,Public,NonPublic'
    $a.GetType('Paths').GetField('Root', $f).SetValue($null, $m); $a.GetType('Paths').GetField('Game', $f).SetValue($null, "$tmp\g")
    $main = [Activator]::CreateInstance($a.GetType('MainForm'), $true)
    $main.GetType().GetField('rbNext', $f).GetValue($main).Checked = $true      # files only: never talks to a game
    $tabs = $main.Controls | Where-Object { $_ -is [Windows.Forms.TabControl] }
    $p = $tabs.TabPages | Where-Object { $_.GetType().Name -eq 'LooksPage' }; $s = $tabs.TabPages | Where-Object { $_.GetType().Name -eq 'SettingsPage' }
    $get = { param($n) $p.GetType().GetField($n, $f).GetValue($p) }
    $lst = & $get 'lst'; $ch = & $get 'cHero'; $cl = & $get 'cLook'; $on = & $get 'chkOn'
    Ck ($lst.Items.Count -eq 2 -and $on.Checked) 'two heroes, the switch shows on'
    $lst.SelectedIndex = 1
    Ck ($lst.SelectedItem.ToString() -eq 'Warden') 'sorted by name'
    $ch[0].SelectedIndex = 1; $cl[0].SelectedIndex = 1
    $ini = "$m\save\mixed_looks.ini"
    Ck ((Get-Content $ini -Raw) -match '(?s)\[KnightChampion\].*helm=22') 'pick: Kensei helmet 2 is in mixed_looks.ini'
    $ch[0].SelectedIndex = 0
    Ck (-not ((Get-Content $ini -Raw) -match 'helm=')) 'normal piece: the line is gone'
    $ch[3].SelectedIndex = 1
    $t = Get-Content $ini -Raw
    Ck ($t -match 'weapon1=41' -and $t -match 'weapon2=42' -and $t -match 'weapon3=43' -and $t -notmatch 'weapon=') 'whole weapon: its three parts are in the file'
    Ck ($ch[4].SelectedIndex -eq 1 -and $ch[6].SelectedIndex -eq 1) 'the single parts show it too'
    $ch[4].SelectedIndex = 2
    $t = Get-Content $ini -Raw
    Ck ($t -match 'weapon1=31' -and $t -match 'weapon2=42' -and $ch[3].SelectedIndex -eq 0) 'another blade: only that part, no whole weapon any more'
    $ch[3].SelectedIndex = 1; $ch[3].SelectedIndex = 0
    Ck (-not ((Get-Content $ini -Raw) -match 'weapon')) 'normal weapon: all three lines are gone'
    $lst.SelectedIndex = 0
    Ck (($p.GetType().GetField('lPiece', $f).GetValue($p))[6].Text -eq 'Weapon: Pommel') 'the part has the name the game gives it'
    $on.Checked = $false
    Ck ((Get-Content "$m\offline.ini" -Raw) -match 'mixed_armor=0') 'switch off is in offline.ini'
    $on.Checked = $true
    $s.GetType().GetMethod('Save', $f).Invoke($s, $null)
    Ck ((Get-Content "$m\offline.ini" -Raw) -match 'mixed_armor=1') 'saving Settings keeps the switch'
} finally { Remove-Item -Recurse -Force $tmp -ErrorAction SilentlyContinue }
if ($bad) { "$bad FAILED"; exit 1 } else { 'OK: Mixed looks tab'; exit 0 }

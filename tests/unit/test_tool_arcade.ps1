# Cross-check of the in-game arcade quest editor (src/overlay/overlay_arcade.inc) against OfflineTool's Arcade tab: quest files
# made by one open in the other and are written back the same.
#   A. OfflineTool makes a quest (random chapters, card text with < > & ', chapter text, a map, bot level, base);
#      the in-game editor opens it and saves it: the "builder" block, "custom" and "itemId" are the same text, the
#      missions and modifiers the same, the random picks (map variant, bots) valid for the chapter.
#   B. The same quest without its builder block (a quest written by hand): both import it (OfflineTool's ImportRaw)
#      and save it: the same builder block.
#   C. The in-game editor makes a quest by key presses (name, level, card text, base, a second chapter; chapter 1:
#      type, difficulty, map, layout, name, text, two modifiers, two enemies); OfflineTool opens it and builds the
#      same builder block, and the values are the ones keyed in.
# OfflineTool is driven by reflection; the editor in the offline preview (build/preview/ov_preview.exe, OV_ARCADE).
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$repo = Split-Path -Parent (Split-Path -Parent $here)
$exe = Join-Path $repo 'build\OfflineTool.exe'
$pv = Join-Path $repo 'build\preview\ov_preview.exe'
$root = Join-Path $here 'tmp_arcade'
if (Test-Path $root) { Remove-Item -Recurse -Force $root }
$toolRoot = Join-Path $root 'tool'; $gameArc = Join-Path $root 'game'
New-Item -ItemType Directory -Force (Join-Path $toolRoot 'tools'), (Join-Path $toolRoot 'custom_arcade'), $gameArc | Out-Null
Copy-Item (Join-Path $repo 'data\arcade_builder_data.js') (Join-Path $toolRoot 'tools\arcade_builder_data.js')
$toolArc = Join-Path $toolRoot 'custom_arcade'
$fail = 0
function Check($ok, $what) { if ($ok) { "ok    $what" } else { "FAIL  $what"; $script:fail++ } }

Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Web.Extensions
$asm = [Reflection.Assembly]::LoadFrom($exe)
$BF = [Reflection.BindingFlags]'Instance,Static,Public,NonPublic'
$paths = $asm.GetType('Paths')
$paths.GetField('Root', $BF).SetValue($null, $toolRoot)
$paths.GetField('Game', $BF).SetValue($null, $toolRoot)
$mf = [Activator]::CreateInstance($asm.GetType('MainForm'))
$ap = [Activator]::CreateInstance($asm.GetType('ArcadePage'))
$T = $asm.GetType('ArcadePage')
function F($n) { $T.GetField($n, $BF).GetValue($ap) }
function M($n) { $T.GetMethod($n, $BF) }
$js = New-Object System.Web.Script.Serialization.JavaScriptSerializer
$js.MaxJsonLength = [int]::MaxValue
$data = $js.DeserializeObject(((Get-Content -Raw (Join-Path $toolRoot 'tools\arcade_builder_data.js')) -replace '^[^{]*', '' -replace ';?\s*$', ''))

function Builder($text) { $i = $text.IndexOf('"builder":'); return $text.Substring($i, $text.Length - $i - 1) }
function Part($text, $key) { $o = $js.DeserializeObject($text); return $js.Serialize($o[$key]) }
function Pv([string[]]$more) { & $pv (Join-Path $root 'shot.bmp') 1920 1080 arcade 10 10 @more | Out-Null }
# missions, modifiers the same; maps and bots valid for the chapter (they are random picks)
function SameQuest($a, $b, $what) {
    $qa = $js.DeserializeObject($a); $qb = $js.DeserializeObject($b)
    $ea = $qa['obj']['data']['encounters']; $eb = $qb['obj']['data']['encounters']
    $chs = $qb['builder']['chapters']
    $ok = $ea.Count -eq $eb.Count; $why = ''
    for ($i = 0; $ok -and $i -lt $ea.Count; $i++) {
        if ($ea[$i]['definitionId'] -ne $eb[$i]['definitionId']) { $ok = $false; $why = "chapter $i mission"; break }
        $pa = @($ea[$i]['properties'] | ForEach-Object { $_['nameId'] }); $pb = @($eb[$i]['properties'] | ForEach-Object { $_['nameId'] })
        if (($pa -join ',') -ne ($pb -join ',')) { $ok = $false; $why = "chapter $i property names"; break }
        $ch = $chs[$i]
        foreach ($p in $eb[$i]['properties']) {
            $n = $p['nameId']
            if ($n -eq 'mapChoices') {
                $ids = @{}; foreach ($q in $p['values'][0]['properties']) { $ids[$q['nameId']] = $q['values'][0]['value'] }
                $loc = $ids['locationID']                   # shared by a map's layouts: all four ids pick the layout
                $m = $data['maps'] | Where-Object { $_['locationID'] -eq $loc -and $_['contextID'] -eq $ids['contextID'] -and
                                                   $_['divisionID'] -eq $ids['divisionID'] -and $_['worldID'] -eq $ids['worldID'] } | Select-Object -First 1
                if (-not $m -or ($ch['map'] -ne '' -and $m['name'] -ne $ch['map']) -or ($ch['layout'] -ne 0 -and $m['layout'] -ne $ch['layout'])) { $ok = $false; $why = "chapter $i map $loc" }
            } elseif ($n -match '^bot_(\d)_bsdChoices$') {
                $k = [int]$Matches[1]; $en = if ($k -lt $ch['enemies'].Count) { $ch['enemies'][$k] } else { $ch['enemies'][0] }
                $bot = $data['bots'] | Where-Object { $_['id'] -eq $p['values'][0]['value'] } | Select-Object -First 1
                if (-not $bot -or ($en['hero'] -ne '' -and $bot['hero'] -ne $en['hero'])) { $ok = $false; $why = "chapter $i bot $k" }
            } else {
                $o = $ea[$i]['properties'] | Where-Object { $_['nameId'] -eq $n } | Select-Object -First 1
                if ($o['values'][0]['value'] -ne $p['values'][0]['value']) { $ok = $false; $why = "chapter $i $n" }
            }
        }
    }
    Check $ok "$what (missions, modifiers; maps and bots valid) $why"
}

# the engine's names: Champion = Warden, Kensei, Raider; Hybrid = Lawbringer, Nobushi, Valkyrie (they were the other way round until 12-26)
$who = @{}; foreach ($b in $data['bots']) { $who[($b['name'] -replace '^BSD_TDM_(M_|F_)?', '' -replace '_Rank\d$', '')] = $b['hero'] }
Check (('Knight_Champion', 'Samurai_Champion', 'Viking_Champion', 'Knight_Hybrid', 'Samurai_Hybrid', 'Viking_Hybrid' | ForEach-Object { $who[$_] }) -join ' ' -eq 'Warden Kensei Raider Lawbringer Nobushi Valkyrie') 'the heroes have their own names'
$twice = $data['encounters'] | Where-Object { $_['id'] -eq 3530851131 }
Check ($T.InvokeMember('MissionNote', [Reflection.BindingFlags]'InvokeMethod,Static,NonPublic,Public', $null, $null, [object[]]@($twice.psobject.BaseObject, 2)) -eq '(this mission has 3 enemies: enemy 2 comes twice)') 'a mission says when an enemy comes twice'

# ---- A. OfflineTool -> in game
(F 'nGenCount').Value = 3
(F 'cGenDiff').SelectedIndex = 2
(M 'Generate').Invoke($ap, @())
$chs = F 'chapters'
$chs[0].name = 'The <first> & only'; $chs[0].text = "It's on"
$chs[1].map = $data['maps'][5]['name']; $chs[1].layout = [int]$data['maps'][5]['layout']
# more than the game's 4 modifiers for one fighter: 7 for the players, 6 for the first enemy of chapter 1
$chs[0].player.Clear(); $chs[0].enemies[0].mods.Clear()
for ($i = 0; $i -lt 7; $i++) { $chs[0].player.Add([string]$data['modifiers'][$i]['id'] + $(if ($i % 2) { "@$($i % 3 + 1)" } else { '' })) }
for ($i = 7; $i -lt 13; $i++) { $chs[0].enemies[0].mods.Add([string]$data['modifiers'][$i]['id']) }
(F 'tTitle').Text = 'Night <raid> & ''co'''; (F 'tStory').Text = 'Line one'; (F 'tStory2').Text = 'Line two'
(F 'cBotLevel').SelectedIndex = 2; (F 'cBase').SelectedIndex = 5
(F 'tName').Text = 'fromtool'
$null = (M 'Save').Invoke($ap, @())
$f1 = Get-Content -Raw (Join-Path $toolArc 'fromtool.json')
Copy-Item (Join-Path $toolArc 'fromtool.json') (Join-Path $gameArc 'fromtool.json')
$env:OV_ARCADE = $gameArc
Pv @('alvl=1', 'aopen=fromtool', "f=$(8 + 3 + 2)", 'keys=E')          # rows: 8, 3 chapters, Add, Random, Save
$f2 = Get-Content -Raw (Join-Path $gameArc 'fromtool.json')
Check ($f1 -ne $f2) 'A: the editor saved the file again (random picks differ)'
Check ((Builder $f1) -ceq (Builder $f2)) 'A: builder block the same'
$q1 = $js.DeserializeObject($f1); $slots = @($q1['obj']['data']['encounters'][0]['properties'] | Where-Object { $_['nameId'] -match '^playerModifierSlot_|^bot_0_modifierSlot_' })
$m = $data['modifiers']; $want = "0:0:0:$($m[11]['id']) 0:0:0:$($m[12]['id']) 0:4:0:$($m[4]['id']) 0:4:3:$($m[5]['id']) 0:4:0:$($m[6]['id'])"
Check ($slots.Count -eq 8 -and $q1['custom']['more'] -eq $want) "A: 4 modifiers for a fighter in the game's own places, the others in 'more'"
Check ((Part $f1 'custom') -ceq (Part $f2 'custom') -and (Part $f1 'itemId') -ceq (Part $f2 'itemId')) 'A: custom and itemId the same'
SameQuest $f1 $f2 'A:'

# a mission whose second enemy comes twice: both of them get what is more than the game's 4; enemies not chosen are like the first
$chs = $T.GetField('chapters', $BF).GetValue($ap); $six = @(0..5 | ForEach-Object { [string]$data['modifiers'][$_]['id'] })
while ($chs.Count -gt 1) { $chs.RemoveAt(1) }
$chs[0].enc = [long]3530851131; $chs[0].exact = $true; $chs[0].player.Clear()
while ($chs[0].enemies.Count -gt 1) { $chs[0].enemies.RemoveAt(1) }
$chs[0].enemies[0].mods.Clear(); foreach ($x in $six) { $chs[0].enemies[0].mods.Add($x) }
(F 'tName').Text = 'twice'; $null = (M 'Save').Invoke($ap, @())
$f5 = Get-Content -Raw (Join-Path $toolArc 'twice.json'); Copy-Item (Join-Path $toolArc 'twice.json') (Join-Path $gameArc 'twice.json')
Pv @('alvl=1', 'aopen=twice', "f=$(8 + 1 + 2)", 'keys=E'); $f6 = Get-Content -Raw (Join-Path $gameArc 'twice.json')
$q5 = $js.DeserializeObject($f5); $want = (0..2 | ForEach-Object { "0:${_}:0:$($six[4]) 0:${_}:0:$($six[5])" }) -join ' '
Check ($q5['custom']['more'] -eq $want -and @($q5['obj']['data']['encounters'][0]['properties'] | Where-Object { $_['nameId'] -match '^bot_1_modifierSlot_' }).Count -eq 4) 'an enemy who comes twice, and one not chosen, has all modifiers'
Check ($f5 -ne $f6 -and (Part $f5 'custom') -ceq (Part $f6 'custom')) 'and the same in the in-game editor'
SameQuest $f5 $f6 'twice:'

# an old quest whose missions (picked at random) send an enemy twice: both editors take others when they open it, in every chapter; one the player picked himself stays
$old = $js.DeserializeObject($f5); $c = $old['builder']['chapters'][0]; $all = @()
foreach ($x in $false, $false, $true) { $k = $js.DeserializeObject($js.Serialize($c)); $k['style'] = 'OnFire'; $k['diff'] = 'Hard'; $k['exact'] = $x; $k['enemies'] = @($c['enemies'][0], $c['enemies'][0]); $all += $k }
$old['builder']['chapters'] = $all; $old['builder']['name'] = 'old'
foreach ($d in $toolArc, $gameArc) { [IO.File]::WriteAllText((Join-Path $d 'old.json'), $js.Serialize($old), (New-Object Text.UTF8Encoding $false)) }
(M 'LoadFile').Invoke($ap, @([string](Join-Path $toolArc 'old.json'))); $null = (M 'Save').Invoke($ap, @())
Pv @('alvl=1', 'aopen=old', "f=$(8 + 3 + 2)", 'keys=E')
foreach ($d in $toolArc, $gameArc) {
    $n = @($js.DeserializeObject((Get-Content -Raw (Join-Path $d 'old.json')))['obj']['data']['encounters'] | ForEach-Object { $id = $_['definitionId']; $m = $data['encounters'] | Where-Object { $_['id'] -eq $id }; if ($m['fighters']) { ($m['fighters'] | Measure-Object -Sum).Sum } else { $m['bots'].Count } })
    Check (($n -join ' ') -eq '2 2 3') "$(Split-Path -Leaf (Split-Path -Parent $d)): an old quest opened and saved has the right number of enemies in every chapter ($($n -join ' '))"
}

# ---- B. without the builder block (written by hand)
$raw = $js.DeserializeObject($f1); $null = $raw.Remove('builder')
$rawText = $js.Serialize($raw)
[IO.File]::WriteAllText((Join-Path $toolArc 'raw.json'), $rawText, (New-Object Text.UTF8Encoding $false))
[IO.File]::WriteAllText((Join-Path $gameArc 'raw.json'), $rawText, (New-Object Text.UTF8Encoding $false))
(M 'LoadFile').Invoke($ap, @([string](Join-Path $toolArc 'raw.json')))
$null = (M 'Save').Invoke($ap, @())
$t3 = Get-Content -Raw (Join-Path $toolArc 'raw.json')
Pv @('alvl=1', 'aopen=raw', "f=$(8 + 3 + 2)", 'keys=E')
$g3 = Get-Content -Raw (Join-Path $gameArc 'raw.json')
Check ((Builder $t3) -ceq (Builder $g3)) 'B: imported the same (builder block)'
SameQuest $t3 $g3 'B:'

# ---- C. in game -> OfflineTool
Remove-Item (Join-Path $gameArc '*.json')
# quest rows: 0 Open 1 New 2 Name 3 Level 4 Title 5 Story 6 Story2 7 Base 8 Chapter 1 9 Add 10 Random 11 Save (one chapter)
Pv @('alvl=1', 'f=2', 'keys=E#EDRRDE#EDE#EDDRRRDDEDDDE', 'text=ingame|Hi <there> & ''you''|Story one')
Check (Test-Path (Join-Path $gameArc 'ingame.json')) 'C: the editor saved ingame.json'
# chapter rows: 0 type 1 difficulty 2 map 3 layout 4 name 5 text 6 your modifiers 7 enemies ...
Pv @('alvl=2', 'aopen=ingame', 'ach=0', 'f=0', 'keys=RDRDRRDRDE#EDE#EDERRDRXDR', 'text=Ch one|Text one')
# saving needs the quest page: open again at its Save row (12 with two chapters)
$tmpq = Get-Content -Raw (Join-Path $gameArc 'ingame.json')
Check ($tmpq -notmatch 'Ch one') 'C: chapter edits are only in memory until saved'
Pv @('alvl=2', 'aopen=ingame', 'ach=0', 'f=0', 'keys=RDRDRRDRDE#EDE#EDERRDRXDRXDDDDE', 'text=Ch one|Text one')
$g4 = Get-Content -Raw (Join-Path $gameArc 'ingame.json')
$b = $js.DeserializeObject($g4)['builder']
$c0 = $b['chapters'][0]
"  in game: name=$($b['name']) level=$($b['custom']['botLevel']) title=$($b['custom']['title']) base=$($b['base']) chapters=$($b['chapters'].Count)"
"  chapter 1: style=$($c0['style']) diff=$($c0['diff']) map=$($c0['map']) layout=$($c0['layout']) name=$($c0['name']) text=$($c0['text']) player=$($c0['player'] -join ',') enemies=$($c0['enemies'].Count)"
Check ($b['name'] -eq 'ingame' -and $b['custom']['botLevel'] -eq 2 -and $b['custom']['title'] -eq "Hi <there> & 'you'" -and $b['custom']['story'] -eq 'Story one' -and
       $b['base'] -eq $data['bases'][3]['itemId'] -and $b['chapters'].Count -eq 2) 'C: quest values as keyed in'
$mapNames = [string[]]@($data['maps'] | ForEach-Object { $_['name'] } | Select-Object -Unique)
[Array]::Sort($mapNames, [StringComparer]::Ordinal)                     # like the editor (std::sort)
Check ($c0['style'] -eq '3v1' -and $c0['diff'] -eq 'Hard' -and $c0['map'] -eq $mapNames[1] -and
       $c0['layout'] -ne 0 -and $c0['name'] -eq 'Ch one' -and $c0['text'] -eq 'Text one' -and $c0['player'].Count -eq 2 -and $c0['enemies'].Count -eq 2) 'C: chapter values as keyed in'
Copy-Item (Join-Path $gameArc 'ingame.json') (Join-Path $toolArc 'ingame.json')
(M 'LoadFile').Invoke($ap, @([string](Join-Path $toolArc 'ingame.json')))
$t4 = $js.Serialize((M 'BuildItem').Invoke($ap, @()))
Check ((Builder $g4) -ceq (Builder $t4)) 'C: OfflineTool opens it and builds the same builder block'
Check ((Part $g4 'custom') -ceq (Part $t4 'custom') -and (Part $g4 'itemId') -ceq (Part $t4 'itemId')) 'C: custom and itemId the same'
# the number keys in a modifier list: 1 2 3 = that strength, 0 = Auto, with Shift for all that are on
function PlayerMods { return ($js.DeserializeObject((Get-Content -Raw (Join-Path $gameArc 'ingame.json')))['builder']['chapters'][0]['player']) -join ' ' }
$p0 = PlayerMods
Pv @('alvl=2', 'aopen=ingame', 'ach=0', 'f=6', 'keys=E3D2D0XXDDDDE'); $p1 = PlayerMods
Pv @('alvl=2', 'aopen=ingame', 'ach=0', 'f=6', 'keys=E!XXDDDDE'); $p2 = PlayerMods
$p = @($p1 -split ' '); $only = @($p | ForEach-Object { $_.Split('@')[0] })
Check ($p.Count -eq 3 -and $p[0] -eq "$($only[0])@3" -and $p[1] -eq "$($only[1])@2" -and $p[2] -eq $only[2]) "C: number keys set the strength ($p0 -> $p1)"
Check ($p2 -eq (($only | ForEach-Object { "$_@1" }) -join ' ')) "C: with Shift for all that are on ($p2)"
Remove-Item Env:\OV_ARCADE
Remove-Item -Recurse -Force $root
if ($fail) { "FAILED: $fail check(s)"; exit 1 } else { 'OK: in-game arcade editor matches OfflineTool'; exit 0 }

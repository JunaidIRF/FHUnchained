# How the mod works

## The idea
The game folder of build 70.737 has two exes. The mod uses `scimitar_memtagfinal_x64.exe`, which still has the developer console and the DEV CHEATS menu. Windows
loads `version.dll` from the game folder before the system's, so ours gets in without touching a game file: it passes the real functions on and
changes the game in memory while it runs. Nothing on disk is patched, and without the DLL the game is the original again.

Two things make the game playable offline: it has to believe that the sign-in worked, and everything a server normally answers (profile, inventory, store, quests) has
to come from local files.

## Start
1. `DllMain` (`src/version_proxy.c`): reads `offline.ini`, loads the real `version.dll`, makes the data folders the game expects.
2. `PatchThread` -> `apply_patches`: every patch and hook. The list is at the top of `version_proxy.c`: sign-in, the offline state of the menu flow, Storm
   (the network engine, needed for LAN), the store files.
3. The first console update on the game's main thread: the `fh_` commands, the mods in `mods\`, the first frame of the overlay.

**Every patch checks the bytes it replaces.** When they are different, it logs "SKIPPED" and leaves the code alone. Addresses in the code are offsets
from the exe's base (`g_game_base + 0x...`); `FUN_14...` in comments are Ghidra's names with the base 0x140000000.

## The source
`version_proxy.c` is one big file that includes the others, so they all share its helpers (`install_detour`, `conlog`, `mod_file` ...). That makes one object file, and
the order of the includes matters.

| File | What |
|---|---|
| `src/version_proxy.c` | start, patches, sign-in, saves (profile, inventory, campaign), gear, arcade and story offline, LAN, modifiers, big matches, console, key |
| `src/fhu_core.inc.c` | the mod API: loading mods, events, the round hold, `fh_input` |
| `src/moves/moves.c` | `fh_move`: values of moves, the files in `movesets\`, LAN |
| `src/moves/moveanim.c`, `movelink.c`, `movereplace.c`, `movedodge.c` | animation copies, added links and buttons, whole-move copies, undodgeable attacks |
| `src/moves/movecopy.c`, `movevoice.c` | private copies of moves with their follow-ups and hit reactions, whole movesets; what is heard with a move |
| `src/moves/movegate.c` | changes of the move graphs begin on all PCs of a LAN match in the same step of the fight |
| `src/moves/moveeffect.c` | what a hit leaves behind (bleeding, fire), the value `effect` |
| `src/moves/moveapi.c` | move names (`movedb.json`) and the mods' move functions |
| `src/features/mixlooks.c` | Mixed looks |
| `src/features/apollyon.c` | the Warden as Apollyon, the story's boss: her hero entry, boss moves, voice |
| `src/features/logs.c` | dates in the logs, the logs of the last starts |
| `src/features/storyhero.c` | another hero in the story (`fh_storyhero`) |
| `src/features/arcmods.c` | custom arcade quests: more than 4 modifiers for one fighter |
| `src/features/featsound.c` | the sound banks of two feats that nobody loads |
| `src/features/oldmoves.c` | the launch movesets, and those of the guardian, captain and commander |
| `src/features/emotes.c`, `fightinfo.c` | emotes; kills, hits, feats, health for the API |
| `src/features/bigfix.c`, `clothfix.c` | crash guards and the crash log; faster cloth |
| `src/features/bankfix.c` | sounds whose bank nobody in the match brings along (`[sound] bigmatch_audio=1`) |
| `src/features/botspawn.c` | bots that come and go during a match (`bot_add`, `bot_remove`, `fh_bots`), also certain characters (`bot_add_as`, names in `bot_table.h`); officers and soldiers (`soldier_add`, `fh_bots soldier`), in a LAN match the same ones on every PC (`fh_bots soldierlan 1` = that way alone, for tests) |
| `src/features/camera.c` | where a place of the map is in the picture (`to_screen`, `marker`, `ray`), a camera of a mod's own (`camera_set`) |
| `src/features/hud.c` | the game's own HUD: hide parts, own texts and scores in the bar at the top (`hud_show`, `hud_text` ..) |
| `src/features/boosts.c` | the map's boosts: where they are, moving them (`boosts`, `boost_move`, `fh_boosts`) |
| `src/features/rules.c` | what the fighters may do in this match: feats, feints, reviving ... (`rule`, `fh_rule`) |
| `src/features/fighters.c` | one fighter: his own rules, a disguise as an object, silence, jumps, his health, outlines, voices, blocked keys (`fighter_rule`, `disguise`, `mute_fighter`, `jump`, `max_health`, `outline`, `voice_play`, `input_block`, `fh_fighter`); `share`, `end_round`, `map_object`, `after` |
| `src/features/ffa.c` | everyone against everyone, also in how they look, the map's start places (`free_for_all`, `start_places`, `fh_ffa`) |
| `src/features/props.c` | (with `propturn.c`, `propbreak.c`, `proplive.c`, `proplan.c`, `propback.c`, `propsum.c`, `walls.c`) objects of the game's files in the running match, also for the fight's own physics (`prop_add`, `fh_prop`), lines through the map (`trace`); the list in `prop_table.h` |
| `src/features/proplan.c` | the same in a LAN match: solid from the step of the fight on that all PCs agreed on |
| `src/features/propback.c` | the same when the fight goes back a few steps (it does on a LAN): the change undone, and done again in its step |
| `src/features/keep.c` | what our code remembers about feats and jumps, put back when the fight goes back (hook_SimWork in props.c) |
| `src/features/walls.c` | where a placed object is a wall, measured from its solid shape (no game in it, `tests/unit/test_walls.c` runs it) |
| `src/features/matchno.c` | LAN: the host numbers his matches, so a PC that joined doesn't take the last match's rules and objects into the next one |
| `src/features/fxpool.c` | effects that were missing after some matches (a parry's sparks): objects left over from an earlier match are used again |
| `src/features/roundkeep.c` | a round that one team can't win (`keep_round`, `fh_keepround`) |
| `src/features/lancheck.c` | LAN: the PCs compare the version of FHUnchained and their mods, a notice when something differs |
| `src/features/diffver.c`, `closelobby.c` | who may come into a match: only the same version (`fh_allowdiffver`), nobody any more (`fh_closelobby`) |
| `src/features/teamsel.c` | the team selection page with more than four players in a team |
| `src/features/propsum.c` | LAN: the same number for a placed object in the snapshots by which the game compares the PCs |
| `src/features/modview.c` | which modifiers a fighter has, whoever gave them (`fh_mods on`, the in-game window's Modifiers page), and more than 4 icons over him (`fh_mods icons`) |
| `src/features/featgive.c` | any feat into a hero's slot (`give_feat`, `fh_feat`), locked feats (`lock_feats`), a feat's cooldown (`feat_set`); the list of feats in `feat_table.h` |
| `src/features/featanim.c` | the animation a given feat borrows from the hero's own feats (`fh_feat anim`); what each hero has in `feat_anims.h` |
| `src/features/featlan.c` | the same in a LAN match: another hero's move is used from the simulation step on that all PCs agreed on |
| `src/features/nonet.c`, `menuscene.c`, `modguard.c` | no network adapter; the menu's background; a failing mod is switched off |
| `src/features/flowcmd.c`, `dataload.c`, `hwwatch.c`, `profile.c`, `fxlog.c` | developer commands |
| `src/overlay/` | the overlay and the in-game tool, see [IN_GAME_TOOL.md](IN_GAME_TOOL.md) |
| `src/*/*.h` | mostly tables made by `research/generators` and `research/game_files` (the first line says by what) |

OfflineTool (`tools/offlinetool`) is a Windows Forms program: `OfflineTool.cs` (window, settings, arcade, modifiers), `MovesPage.cs` and `MovesCopy.cs`, `LooksPage.cs`, `ModChooser.cs` (the window that chooses modifiers), `MapPage.cs` (layouts of the map editor), `GearGen.cs` (turns
`save\gear.ini` into the items the game loads; the launcher runs it before every start).

## Files at run time
In `<game>\FHUnchained`:

| File | What |
|---|---|
| `offline.ini` | settings |
| `save\` | profile, inventory, campaign, gear.ini, mixed_looks.ini |
| `maps\` | layouts of the map editor (`name x y z heading size solid` a line, the two tilts and the line of what a lever moves when there are any); `_running.txt`: the running match for OfflineTool, written while its Map editor tab asks (`fh_prop watch`) |
| `movesets\`, `custom_arcade\`, `mod_presets\`, `mods\` | move changes, quests, modifier presets, mods |
| `bazaar_cache\`, `analysis\`, `arcade_adventures.json` | store and catalogue data of the game |

In the game folder: `fh_console.log` (what the mod did), `version_proxy.log` (patches), `game_internal.log` (the engine's own log), each switched in
`offline.ini`. At the next start they go to `FHUnchained\logs` with the date they began in the name; ten of each are kept (`src/features/logs.c`). Every line has its date, and
`fh_console.log` begins with the version (`src/fhu_version.h`), the checksum of `version.dll`, Windows and the graphics chip. `fh_cmd.txt` is the control channel: lines written there are run as console commands. OfflineTool and the live tests use it.

## Threads
The game runs menus and console on the main thread, the fight on simulation threads, and drawing on its own. Hooks are called from any of them, so shared state has
locks or is a single value. Mods only ever run on the main thread: events are queued and handed over once a frame.

The simulation is **deterministic**: every PC of a LAN match calculates the same fight from the same inputs. Anything that changes the fight has to happen on every PC at the same
simulation time. This is why the host sends a time with every change and it happens about a second later.

## LAN
The game's own LAN sessions (Storm) do the match. The mods of the PCs talk over a small UDP channel of their own ("FHU link"): text messages `FHU1|<type>|...`. The host
sends its modifiers, moves, links, looks switch and game mode again every second or when they change, so a PC that joins later gets them too. The host decides.

## Moves
The game's fight is data: a hero has a *root set* of decision graphs, a graph has *move nodes*, and a node has links to other nodes with conditions and time windows. The move
editor changes loaded nodes in memory and puts the old value back when an edit goes. `data/movedb.json` has all moves with names, ids and the game's own values; it is made from
the game's files (`research/README.md`). Details are in `research/findings/`.

## Developer commands
The commands for research and tests are in [COMMANDS.md](COMMANDS.md), in their own section; the comment at each command in the source has the details. That file is made by
`research/generators/commands_md.py`: a new command goes in there, and the unit tests complain when one is missing.

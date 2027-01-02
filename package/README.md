# For Honor: Unchained (FHU)

Play For Honor without Ubisoft Connect. Story, arcade, custom matches and LAN with friends.

## Install

With pictures: [setup guide](https://junaidirf.github.io/unchained-docs/)

1. Download `FHUCDownloader_standalone.zip` from the [FHUC Downloader](https://github.com/JunaidIRF/FHUCDownloader/releases/latest).
2. Extract the whole zip and start `FHUCDownloader.exe`.
3. Choose **I have For Honor installed**, or **Download For Honor** (116 GB).
4. If you have it installed, choose one:
   - **Keep my game as it is**: makes a separate folder. About 5 GB more, on the same drive.
   - **Patch this folder directly**: changes the game in that folder. Use a copy.
5. When it's done, press **Play**.

## Start

- Press **Play** in the downloader, or run `FHUnchained\launch_offline.bat`.
- For LAN, run `FHUnchained\allow_lan_firewall.bat` once on each PC.

## What you can do

- Story, arcade and custom matches, saved on your PC. Everything is unlocked
- Your own arcade quests, made in OfflineTool
- Matches with bots, up to 24 per team, or 32 per team with `fh_humans 1`
- LAN with friends, also arcade and story together
- Game modes: survival, prop hunt, last man standing, card duel
- Map editor, emote wheel (F5, or both sticks pressed), move editor, mixed looks

## Play on LAN

1. Every PC needs the same version of FHUnchained and the same mods. Other versions can't join.
2. Host: DEV CHEATS > CUSTOM MATCH > CREATE ONLINE MATCH.
3. Everyone else: JOIN MATCH.

For arcade together, the host types `fh_arcadecoop 1` and starts a quest. For the story, `fh_storycoop 1` and a mission: a waiting room opens, the others join, the host starts.

## Console

Press `` ` `` (left of 1) in the game.

**[All commands](https://github.com/JunaidIRF/FHUnchained/blob/main/docs/COMMANDS.md)**

The ones you need most:

| Command | What it does |
|---|---|
| `fh_help` | the commands, in the game |
| `fh_overlay` | the Unchained window: settings, moves, gear, modifiers, looks |
| `fh_maxplayers <0-32>` | players per team, 0 = normal |
| `fh_bots add <team> [name]` | one more bot in your match, also a boss: `fh_bots add 2 Ragnar` |
| `fh_gamemode <name>` | `survival`, `prophunt`, `lastman` or `cardduel` in the next match, 0 = normal ([how they play](https://github.com/JunaidIRF/FHUnchained/blob/main/docs/COMMANDS.md#survival)) |
| `fh_mapedit` | the map editor, in a match ([keys](https://github.com/JunaidIRF/FHUnchained/blob/main/docs/COMMANDS.md#map-editor)) |
| `fh_mods add <name>` | an arcade modifier for everyone |
| `fh_gear max` | your hero's gear at its best |
| `fh_gear pieces 4` | 4 of each piece to choose from |
| `fh_emote list` | all emotes of your hero |
| `fh_apollyon 1` | your Warden is Apollyon |
| `fh_storyhero <hero>` | the story with any hero, 0 = normal |
| `fh_survival players 8` | survival for 8, up to 16 |
| `fh_closelobby 1` | nobody else can join your match |

Another key for the console: `fh_consolekey f10`, or in OfflineTool under Settings.

## OfflineTool

`FHUnchained\OfflineTool.exe` changes things without the console. Changes go to the running game, or apply at the next start.

- **Gear**: gear, perks and looks of every hero
- **Arcade**: your own quests
- **Modifiers**: presets for matches
- **Moves**: damage, speed, timings, feints, chains, or another hero's move ([more](https://github.com/JunaidIRF/FHUnchained/blob/main/docs/COMMANDS.md#changing-moves))
- **Map editor**: your layouts from above
- **Settings**: name, LAN IP, console key, big matches, delete the save

## Files (in `FHUnchained`)

- `offline.ini`: name, LAN IP, logs on/off, console key, start without a network adapter
- `save\`: your save, back it up
- `custom_arcade\`: your quests
- `mod_presets\`: your modifier presets
- `movesets\`: your move changes (one `.txt` per hero, from OfflineTool), `movedb.json` and `movechains.json` (the lists of moves, don't edit), `profiles\` and `history\` (for Undo)
- `maps\`: your layouts of the map editor (made with the first one you save)
- `mods\`: the mods
- `logs\`: the logs of the last starts, with their dates. The newest one is `fh_console.log` in the game folder. Send it when something doesn't work.
- `sdk\`: the kit for making mods
- `COMMANDS.md`: all commands

## Notes

- Story together: joining late breaks the match. No feat screen in co-op.
- On a LAN everyone fights with the host's moves.
- No chat history (T) offline.
- No gear or currency rewards after matches yet.
- To play online, start your normal game, never the Unchained one.
- Your saves are in `FHUnchained\save`. Copy them before you delete the folder.

## Licence
For Honor: Unchained, Copyright (C) 2026 [JunaidIRF](https://junaidirf.github.io). GPL-3.0, see `LICENSE.txt`; the modding kit in `sdk` is MIT;
parts by others are in `THIRD_PARTY.md`.

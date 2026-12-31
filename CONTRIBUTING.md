# Contributing

Bug reports, fixes, findings and example mods are welcome.

## Reporting a problem
Say what you did, what happened and what you expected, and whether it was offline or LAN. Set `mod_diagnostics=1` in `FHUnchained\offline.ini`, do it
again, and add the end of `fh_console.log` (game folder). After a crash the lines that start with `! crash:` matter most. The log can contain your player name
and LAN address: look through it first.

## Never post or commit
- Files of the game: DLLs, `.forge`, `bazaar_cache`, texts, pictures
- Decompiled code of the game. Addresses, structure layouts and descriptions in your own words are fine
- Saves, logs with names, keys, accounts

`.gitignore` is a whitelist, so most of this can't be added by accident.

## Code
- The mod works with one game build, 70.737. Every hook checks the bytes it replaces and stays off when they differ: keep it that way.
- **Defaults are plain For Honor.** A new feature is off until somebody turns it on. Only guards against crashes are always on.
- Switches are `1 | 0` and take effect at once where possible. Console answers are short, details go to the log.
- Settings of a match last until the game closes; preferences are saved in `offline.ini`.
- On LAN the host decides. Anything that changes the fight has to be the same on every PC.
- Keep it simple, comment why, and write down how you found something about the game (`research/findings/`).
- C for the game side, C++ only for the overlay. Names and style like the code around it.

Run `build.bat test` before a pull request, and try the change in the game: say what you tested.

By contributing you agree that your work is under the licence of the folder it is in.

## Where things are
| Folder | What |
|---|---|
| `src/` | `version.dll`: hooks, saves, LAN, moves, looks, the in-game tool. Start with [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) |
| `tools/offlinetool/` | OfflineTool (C#) |
| `sdk/`, `examples/` | the mod API, its guide, and the example mods (four of them whole game modes: survival, prop hunt, last man standing, card duel) |
| `research/` | [how the game works inside](research/findings/README.md), and the scripts that found it out |
| `data/` | the list of moves and the arcade editor's lists (made by scripts) |
| `package/` | launcher, firewall helper and the players' guide |
| `tests/` | `unit/` without the game, `live/` drives a running game |
| `upc_emulator/` | an offline `upc_r2_loader64.dll`, based on Mr Goldberg's. Possibly not needed, see its readme |
| `tools/` | packing scripts and helpers |

## What is not here
- **Game files**: no Ubisoft DLLs, no data archives, no texts. The store data the game needs offline (`bazaar_cache`, `analysis`) is Ubisoft's too.
- **Decompiled code**: `research/` has our notes and scripts, not their output.
- The downloader has [its own repo](https://github.com/JunaidIRF/FHUCDownloader).
- The history was cleaned before publishing: private notes, raw logs and game data were taken out, so some old commits refer to files that are gone.

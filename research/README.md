# Research

How the mod's knowledge of the game was made, and can be made again. Nothing here contains game code or game files: the scripts read **your own**
copy of the game (build 70.737) and write into a private folder outside the repo (`tools/paths.py`, `local.ini`).

| Folder | What |
|---|---|
| [findings/](findings/README.md) | the notes: how the game does things, with addresses |
| [ghidra/](ghidra/README.md) | decompiling the game with Ghidra and asking questions about it (`q.py`) |
| game_files/ | reading the game's archives (`.forge`): move database, UI movies, pictures, objects |
| live_memory/ | reading the running game's memory: classes, moves, links |
| generators/ | scripts that write tables of the mod (`src/*/*.h`, `data/`) |

Python 3 on Windows; some scripts need `pip install pefile capstone`. `<pid>` = the process id of `scimitar_memtagfinal_x64.exe`.
`python tools/paths.py` shows the folders that are used.

## game_files
| Script | What |
|---|---|
| `forge.py` | the archive reader all others use (archive tables, entries, decompression with the game's own `oo2core_7_win64.dll`) |
| `index_objects.py <out.tsv> @registry` | every object of all archives: archive, file id, class, object id, name (about 10 minutes) |
| `find_class.py`, `find_obj2.py`, `find_ref.py` | objects of a class / the file that defines an object / files that mention an id. `FORGES=<glob>` limits the archives |
| `movedb_scan.py <scan dir>` | step 1 of the move database: every fight object and reference -> `marks.pkl`, `refs.pkl` (about 45 minutes) |
| `movedb_build.py <scan dir> <gear_heroes.txt> <moves.json>` | step 2: which hero has which moves |
| `movedb_defaults.py <scan dir> <defaults.json>` | step 3: the game's own values |
| `movedb_links.py <scan dir> <links.json>` | step 3b: every move's length and links |
| `movedb_export.py <moves.json> <defaults.json> <movedb.json> <links.json> <marks.pkl>` | step 4: `data/movedb.json` |
| `movedb_dodge.py <movedb.json> <dodge.json>` | step 5: which attacks can't be dodged |
| `rootset_compare.py` | all root sets (movesets) of each hero, compared with the one in use |
| `animgroup_scan.py`, `asset_groups_scan.py` | animation groups |
| `gen_asset_table.py`, `tex_catalog.py`, `mod_icons2.py`, `ui_tex.py` | the overlay's table of the game's UI pictures (`src/overlay/game_assets_table.h`) |
| `heroanim_table.py` | each hero's animation content (`src/moves/heroanim_table.h`) |
| `uef_dump.py`, `uef_find.py` | the UI movies (Scaleform): shapes, colours, positions of the game's menus |

The steps of the move database are only needed again for another game build.

## live_memory
The engine keeps a type registry: every class with its fields, types and byte offsets, named by the crc32 of the name. It is the best source for
structure layouts. Slot 7 of every engine object's vtable returns its class header.

| Script | What |
|---|---|
| `regdump.py <pid> <out.txt>` | the whole registry (21k classes and enums); save it as `registry_70737.txt` in `paths.DUMPS` |
| `fields.py <pid> <Class>...` | one class's fields with offsets |
| `cls.py <Class>...` | the same from the exe, without the game running |
| `crcnames.py` | the crc32 -> name table these use, made from the exe |
| `movescan.py <pid> [out]` | every loaded move with damage, stamina cost, flags |
| `moveread.py <pid> move\|ability <id>` | the live values of one move: checks `fh_move` changes |
| `movegraph.py <pid> <movedb.json> <hero\|*> <out.txt>` | moves with links, events, phases, tags |
| `branchdump.py`, `nodemap.py`, `phasedump.py`, `timingmap.py` | one part of a move each: links, pointers, phases, all timed parts |
| `ana.py` | import it: cross references and disassembly on the exe |

`tests/live/fhmem.py` is the small library for reading the running game that newer scripts use.

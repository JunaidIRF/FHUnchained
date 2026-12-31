# Building

## You need
- Windows 10 or 11, 64 bit
- [MSYS2](https://www.msys2.org), then in its UCRT64 window: `pacman -S mingw-w64-ucrt-x86_64-gcc`. The build files use the gcc on your PATH, or the one in
  `C:\msys64`. Made and tested with gcc 15.2.
- Nothing for OfflineTool: it uses the C# compiler of the .NET Framework that Windows has
- Python 3 only for packing, research and the live tests

## Build
    build.bat            version.dll, OfflineTool.exe, the example mods, the emulator DLL
    build.bat dll        only one part: dll, tool, mods, upc, preview
    build.bat test       builds what the tests need and runs them

Everything goes into `build\`:

| File | Goes to |
|---|---|
| `build\version.dll` | the game folder |
| `build\OfflineTool.exe` | `<game>\FHUnchained` |
| `build\mods\` | `<game>\FHUnchained\mods` (only the mods you want) |
| `build\upc\upc_r2_loader64.dll` | the game folder, in place of the game's own (keep that one!). See `upc_emulator/README.md` |

While the game runs its DLLs are locked: copy as `version.dll.new` (mods: `<name>.dll.new`) and the launcher or the mod puts it in at the next start.

`package\launch_offline.bat` starts the game with the right flags. It can be in the game folder or in `FHUnchained`.

## Folders
`tools/paths.py` finds the game in the folder above the repo. For any other place make a `local.ini` in the repo's root (it is not in git):

```ini
[paths]
game=C:\Games\For Honor
private=D:\fhu-private
```

`private` is for what can't be in the repo: the output of `research/`. The build files and the unit tests don't read
`local.ini`; for those set the environment variable `FHU_GAME`.

## Tests
`tests/unit/run_tests.bat` (= `build.bat test`) needs no running game, but the game's files: two tests run the game's own machine code next to ours and compare, and the last three draw the in-game tool with
the game's fonts.

`tests/live/` drives a real game through its console channel (`fh_cmd.txt`, `fh_console.log`): `python tests\live\fhlive.py match` starts the game and a match
against a bot by itself, about 4 minutes. Then for example `python tests\live\live_links1.py`. Reports go to `build\reports`. They need the PC
unlocked, and some put your `offline.ini` or saves aside and back: read the top of a script first.

A LAN match with one PC: `tests/live/fhtwo.py` starts a second game from a second folder and both play each other, without a keyboard. The folder (default `F:\FHU_second`, or the environment variable
`FHTWO_DIR`) needs everything of the game folder, `patchsrc` too: hard links do for the `.forge`, `.pck` and `.exe` files, `version.dll`, the `.ini` files and `FHUnchained\` have to be copies, with another player
name in its `offline.ini`. 16 GB of memory are enough for two matches in a row, then start both anew. `fhtwo_props.py` (placed objects), `fhtwo_modes.py` (the example modes, settings, the map editor) and
`fhtwo_arcade.py` (a quest for two) say what differed, if something did. Set `FHTWO_LAG=70 40` for these: messages then come late, as over a slow Wi-Fi (`fh_lan lag`),
and many faults only show that way. More in `research/findings/props.md`.

# The in-game tool

OfflineTool's pages inside the game, drawn like For Honor's own Options pages. Both write the same files and send the same commands, so a change made in
one shows in the other (OfflineTool has a refresh button). `fh_overlay` opens it, `fh_overlay settings|moves|gear|modifiers|arcade|looks` opens a page.

## Parts
| File | What |
|---|---|
| `src/overlay/overlay.cpp` | the Direct3D 11 hook, Dear ImGui, input, the widgets (`w_option`, `w_toggle`, `w_slider`, `w_text_row`, `tips_box` ...) and the mods' own screens |
| `src/overlay/overlay_tool.inc` | the pages: Settings, Moves, Gear, Arcade |
| `src/overlay/overlay_arcade.inc` | the quest editor |
| `src/overlay/overlay_looks.inc` | Mixed looks |
| `src/overlay/overlay_mods.inc` | Modifiers, and the row for one modifier that the quest editor has too |
| `src/overlay/overlay_images.inc` | pictures of mods |
| `src/overlay/game_assets.cpp` | reads fonts and pictures from the player's own game archives. Nothing of the game is shipped |

`overlay.cpp` is C++ and knows nothing about the game's memory: everything it needs comes through the `fhx_...` functions in `src/version_proxy.c`.

## How pages change things
- Settings of this session: the same `fh_` commands a player types. The first row is the mods' game modes (only when a mod adds one); the page scrolls.
- `offline.ini`: written right away, used at the next start (the page says so).
- Moves: lines in `movesets\<Hero>.txt` in OfflineTool's format, then `fh_move reload`. A page rewrites only its own lines. "Edited moves" is offline.ini [moves] edits, "Reset all moves" keeps a copy in `movesets\before_reset`.
- Gear: `fh_gear` and `save\gear.ini`.
- Looks: `save\mixed_looks.ini`.
- Modifiers: `fh_mods add | remove | clear | load | save`. The pictures are the game's own, one for each strength.

## Input
Like the game's menus: arrows and W A S D move, Enter / Space choose, Esc back; on a controller d-pad or left stick, A choose, B back, X reset, LT apply,
with the pictures of the pad in use (Xbox or PlayStation). While the tool is open the game gets no input.

The move names and kill feed on screen hide as soon as a menu of the game opens (`fhx_fighting`).

## Testing without the game
`build.bat preview` makes `build\preview\ov_preview.exe`, which draws the real pages into a picture and takes key presses:

    ov_preview.exe <out.bmp> 1920 1080 <panel|settings|moves|gear|modifiers|arcade|looks> 0 0 [f=<row>]
        [hero=<name> [move=<name or id> [lvl=5|6] [pick=<move>:<k>] [whole]]] [ghero=<name>]
        [alvl=1-4 [aopen=<quest>] [ach=<n>]] [keys=<LRUDEX#> [text=a|b]]

`OV_MOVESETS` / `OV_ARCADE` / `OV_LOOKS` / `OV_GEARINI` send its files to a test folder. `tests/unit/test_tool_*.ps1` drive OfflineTool and this preview with the same
changes and compare what they write.

The same widgets are open to mods (API version 5, `sdk/MODDING.md`, example `examples/optionsdemo`).

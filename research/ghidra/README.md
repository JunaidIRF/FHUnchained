# The game's code, searchable

Scripts that decompile the game's exe (build 70.737) with Ghidra and make the result easy to ask. **The output is made from Ubisoft's code, so it is
not in this repo**: it goes to `research\` in your private folder (`tools/paths.py`). With it, `q.py` answers questions like these. Addresses are
rvas: the game's address minus 0x140000000 (`FUN_141816d54` = rva `1816d54`).

    python q.py fn 1816d54                     the decompiled function
    python q.py grep "\+ 0x318\)" 50           decompiled lines that touch +0x318, with their function
    python q.py callers MoveNode_Dtor          who calls it
    python q.py class WelderCharacterHandler   its vtable and methods
    python q.py str TrainingArena              strings and the functions using them
    python q.py named "^GoToTraining$"         flow message objects and other named globals
    python q.py layout ActorFightDecisionClipNode 318    the field at +0x318, from the type registry

`python q.py` without arguments lists them all. For a function Ghidra did not find: `python disasm.py <rva> [count]`.

## Make it
Needs Ghidra 12 (set `GHIDRA_HOME`, default `C:\ghidra`), Java, about 10 GB of memory and a night.

1. `python run.py analyze` imports and analyses the exe (hours).
2. With the game running: `python ..\live_memory\regdump.py <pid> <private>\research\dumps\registry_70737.txt` (the type registry).
3. `python vtables.py <exe> <registry_70737.txt> <out>\vtables.tsv` and `python named_globals.py <exe> <out>\named_globals.tsv`.
4. `python run.py names`, then `python run.py decompile` (stops and goes on).
5. Optional: `python fieldnames.py` finds names for the registry's hashed fields, then `python run.py types` decompiles again with real structures.
6. Optional: `python ..\game_files\index_objects.py <out>\objects_all.tsv @registry` for `q.py obj`.

## The files it makes (`paths.OUT`)
| File | Made by | What |
|---|---|---|
| decomp\*.c | ExportDecomp.java | every function in address order; each starts with `//== rva name size callers` |
| functions.tsv | ExportIndex.java | rva, size, name, callers, callees |
| calls.tsv, strings.tsv, datarefs.tsv | ExportIndex.java | who calls whom; strings and globals with the functions that use them |
| vtables.tsv | vtables.py | every vtable (15361) with its methods; 5811 named by class |
| named_globals.tsv | named_globals.py | globals with a name set at start (flow messages) |
| known_names.tsv | known_names.py | our names: the functions the mod hooks, and ones found by hand |
| registry_named.txt, fieldnames.tsv | fieldnames.py | the registry with field names; `~` = guessed from words |

`fsm_edges.py` lists the transitions of a menu state machine, `profile_names.py` puts names into the result of `fh_profile`, `wwise_names.py`
finds the name behind a sound id.

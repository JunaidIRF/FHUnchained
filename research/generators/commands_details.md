## In detail

### Survival

`fh_gamemode survival`. Waves of enemies, with a guardian every fourth and a boss every fifth wave. Kills and executions bring points for the shop between the waves.

- Best in Elimination with an endless round timer and one player in each team: `fh_teamsize 1 1`, `fh_teamsize 2 1`.
- On LAN up to four players in the host's team. Each has a shop of their own, all pay from the same points. More players = more enemies from the first wave on.
- The HUD says how far the nearest enemy is when only a few are left. `fh_survival marker 1` also marks them (saved).

### Last man standing

`fh_gamemode lastman`. Everyone against everyone in Elimination, with as many fighters as the teams have. More than 8 start spread over the map.

- After your fall: Q and E watch the others.
- A round has 8 minutes (`fh_lastman time <minutes>`). Then everybody left bleeds slowly, about a minute and a half, until one stands.
- `fh_lastman marker 1` marks the last ones when they are far away (saved).

### Prop hunt

`fh_gamemode prophunt`. One seeker, everybody else hides as an object of the map. In Elimination, with bots for example `fh_teamsize 1 1` and `fh_teamsize 2 5`. Another player seeks each round.

- Props: R rolls another object (three times), H freezes it, Q shouts, Space jumps. Controller: up, down, left, A. All props shout now and then. A small object has little health, a big one about as much as a hero.
- Seeker: Kunai and Long Bow (every 5 seconds), Fury, and a bomb (every 30 seconds) that outlines the props around it for six seconds.
- Times, seeker and keys: `fh_prophunt`, see [Every form](#every-form).

### Map editor

`fh_mapedit`, in a match you host. You leave your hero and fly over the map. Outside the game: the Map editor tab of OfflineTool.

| Key | What it does |
|---|---|
| Right mouse button held | look around |
| W A S D, E, Q | fly; Shift = fast |
| Tab | the list of about 14000 objects, with search and groups |
| Click | puts the object there; with an empty hand it picks one up |
| Wheel | turns it; Ctrl + wheel changes its size |
| X + wheel, C + wheel | tilts it back and forward, to the side; T = upright again. Shift does it finely |
| R, F | lifts and lowers it |
| G | grid |
| M or an arrow key | moves it with the keys: arrows or W A S D, Q and E turn it, Shift = fast, Ctrl = finely; M again = the mouse |
| C | copies a placed object, or takes one like the one of the map you point at |
| Del, Z | removes it, undo |
| L | connects a lever with its gate (unfinished, see `fh_prop usable`) |
| 1 | the placed objects; there a layout is saved and loaded (`FHUnchained\maps`) |

"What it does" in the list:

- Solid, or only seen
- Spikes: who is thrown into them dies
- Fire: burns who stands in it
- Wall: stuns who is thrown at it, on all sides. Solid objects do that by themselves where they are closed (a door, not a doorway)
- Breaks under who stands on it, and comes back after ten seconds
- Can be used, as on the maps: ballistas, levers and pit covers. Unfinished, off until you switch it on, not on a LAN

The group Traps has the game's own spike traps and fires, the group Ladders has ladders you can climb. The group Experimental has the other things of the game's events: the ice of Ice Brawlers, ballistas, levers, gates, more fires. Many of them only stand there or do less than on the maps. Other things with spikes are only decoration until you choose "Spikes". Nobody moves while you build (can be switched off in the list). The objects are gone after the match.

### Modifiers

`fh_mods add <name> [1-3] [who] [life]`, for example `fh_mods add Burns to death Player2`.

- Before a match, or during one you host: then it happens for everyone about a second later. Players who join use the host's list.
- Up to 40 lines. Each fighter has 60 places, the game's own modifiers use them too.
- Presets are in `FHUnchained\mod_presets`, also in OfflineTool's Modifiers tab.
- With pictures: `fh_overlay modifiers`.

### Big matches

- The game has room for 64 fighters: `fh_humans 1` = you and 63 bots, `fh_humans 32` = 32 people and 32 bots. Set it in the menu. Without it, 48 fighters at most.
- The countdown waits until every bot is in.
- `[sound] bigmatch_audio=1` in `offline.ini`: more sound memory, or many fighters stay silent. The sound commands need it, except `fh_soundthreshold`. With more than 8 fighters the announcer doesn't quieten the fight.
- `[performance] fast_cloth=1`: capes, skirts and hair are worked out faster, with the same result (32v32 with bots: 22 to 46 fps on our test PC).

### Mixed looks

`fh_overlay looks`: any hero's helmet, chest, arms and weapon, and the hero skins, on any hero. Off by default, its switch is on the page. The choices are in `save\mixed_looks.ini`; your gear and saves are not changed. On a LAN the host's switch counts for everyone.

### Apollyon

`fh_apollyon 1`: from the next match on your Warden is Apollyon, with her body, sword, voice and moves.

- Heavy attacks: top, top, left, right, right. Started from the left or right the chain goes on from there, also after a light attack.
- Zone attack, or an attack out of a sprint: spinning blade, from the side your guard is on. Dodge, then guard break: impale.
- `fh_apollyon sword beta` is the normal sword, `sword story` the one like the Warden's.
- On a LAN every PC needs the same version. As an enemy: `fh_bots add 2 GMES25_W1_Apollyon`.

### Other movesets

Off again when the game closes. On a LAN each player chooses for their own hero, from the next match on.

- `fh_oldmoves 1`: your hero's moves from the game's launch. Only Warden, Peacekeeper, Lawbringer, Conqueror, Orochi, Kensei, Nobushi, Shugoki, Berserker, Raider, Valkyrie and Warlord have them.
- `fh_npcmoves guardian`, `captain` or `king`: any hero fights like the Breach guardian, a captain or the Breach commander.

### Changing moves

Easiest in OfflineTool's Moves tab. It writes the files in `FHUnchained\movesets`; `fh_move reload` reads them again. The commands do the same until the game closes, and the files use the same words (`replace <move id> <other move id>` and so on).

- `set`: one value. Fields: `fh_move fields`. Also `speed` (%, 100 = normal), `length` (frames, 30 per second) and `link<N>_start`, `link<N>_end` (when link N opens and closes, frames).
- `replace`: the whole other move, with its movement, hit and follow-ups. Up to 128. It is the same move: a value you change counts for the hero it belongs to, too.
- `copy`: a private copy of a move, with values of its own. Then `replace <move id> <copy id>` plays it. `chain <move id>` = it goes on with that move's follow-ups; `react` = also what only the other hero does when hit in it. The tools make the id: `c` and the move's id, filled up with zeros to 16 digits. Its damage and so on: `ability` with an `a` instead of the `c`.
- `add`: a button in a move starts another one. The files take `add <in move> <move to start> <button> [start end]` too.
- `moveset`: one hero's root set instead of another's, for everybody who plays that hero. `replace <move id> <other move id> for <root set>` changes one move of it only for that hero.
- `voice`: `other` (a shout of the hero the move comes from), `shout` (your hero's) or `off`.
- `anim`: only the other move's animation. The other hero's moves are loaded when that hero isn't in the match, up to 6 heroes.
- `link`: a copy of the other move's link N (where it goes and its button: a feint, a chain), if you like only open from frame `start` to `end`. Up to 12 per move, 256 in all.
- On a LAN everyone fights with the host's moves. Changes made during the match wait until it ends.

In the Moves tab you can also:

- change damage, stamina, bleed, unblockable, undodgeable (with the blue glow), range, hyper armor and knockback
- change speed and recoveries, switch feints on and off
- open **Timings**: every move's length and links, with when they open and close
- use **Copy from another hero**: another hero's move with values of its own. Choose whose follow-ups come after it, what happens when you are hit in it, and the voice
- use **A move on a button**: any move of any hero, in a dodge, standing or after a move. **What follows** shows every follow-up with its button
- use **Whole moveset**: fight with every move of another hero
- **Undo** and **Redo**, also after saving; **Profiles** to switch between sets of changes, or save one as a file for a friend

The **Move changes** tab lists everything you changed, with the game's value.


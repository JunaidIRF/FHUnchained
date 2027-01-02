# Console commands

Open the console with the ` key (left of 1). `fh_help` lists the commands, `fh_help <command>` explains one, and a command alone shows its value.

How it is written here:

| | |
|---|---|
| `<name>` | your own word or number there, without the `< >` |
| `[size]` | can be left out |
| `1\|0` | one of these |
| `add`, `list` | exactly this word |

*Made by `research/generators/commands_md.py` from the source.*

**On this page:** [Commands](#commands), [Every form](#every-form), [In detail](#in-detail), [Game modes and mods](#game-modes-and-mods), [Bots: who can come](#bots-who-can-come), [Developer commands](#developer-commands), [Rules](#rules-for-fh_rule-and-fh_fighter), [Feats](#feats-for-fh_feat), [Commands by file](#commands-by-file)

## Commands

### Match

| Command | What follows | What it does |
|---|---|---|
| `fh_maxplayers` | `<0-32>` | Players per team in every match (0 = game default) |
| `fh_teamsize` | `<team 1-4> <0-32>` | Players in one team: &lt;team> &lt;size>, size 0 = as fh_maxplayers; 0 alone = all teams |
| `fh_humans` | `<1-32>` | Player slots, bots get the rest of 64 (normal 16; 1 = 32v32 with bots). In the menu |
| `fh_bots` | `<add\|remove\|change\|kinds> <team> <how many\|character>` | Bots in a running match (host): add 2, add 2 Ragnar, remove 2, change &lt;name>, kinds [text] = who can come |
| `fh_startdelay` | `<0-300>` | Extra seconds before the first round (0 = off) |
| `fh_mods` | `<add\|remove\|clear\|on\|list> <name> <1-3> <who>` | Arcade modifiers in any match: add &lt;name> [1-3] [who] [life], remove, clear, on, list, save, load |
| `fh_selfmods` | `<1\|0>` | Host: 1 = players can give themselves modifiers (saved) |
| `fh_afkkick` | `<1\|0>` | Kick players for inactivity (1 = on, 0 = off, default 0) |
| `fh_closelobby` | `<1\|0>` | Close your lobby (host): nobody else can join, whoever is in stays. 1 = closed, 0 = open |
| `fh_allowdiffver` | `<1\|0>` | Host: 0 = only players with the same version of FHUnchained can join (default), 1 = everybody (saved) |

### Fight

| Command | What follows | What it does |
|---|---|---|
| `fh_fighters` |  | Every hero in the match: place, health, stamina, kills, feats |
| `fh_teleport` | `<who> <to whom\|x y z>` | Any hero somewhere else: &lt;who> to &lt;whom>, or &lt;who> &lt;x> &lt;y> &lt;z> (me = you) |
| `fh_emote` | `<name\|1-4\|list>` | Any emote of your hero: a name or part of it, 1-4 = the equipped ones, list |
| `fh_enemyemotes` | `<1\|0>` | 1 = you can join the paired emotes of enemies too, not only of team mates (saved) |
| `fh_movelog` | `<1\|all\|0>` | Move names on screen: 1 = yours, all = everyone's, 0 = off (saved) |
| `fh_spectate` | `<1\|0>` | After your fall you can watch everybody, also enemies |

### Heroes

| Command | What follows | What it does |
|---|---|---|
| `fh_gear` | `<hero> <setting> <value>` | Gear, perks, looks and level of a hero, or of the one shown last (fh_gear help) |
| `fh_looks` | `<1\|0>` | Mixed looks: any hero's armor, weapon and skin on any hero (choose in fh_overlay looks; saved) |
| `fh_ornament` | `<hero 0-4 setting value>` | Mixed looks: move, turn and resize a hero's ornament, and wear up to four more (also other heroes') |
| `fh_move` | `<reload\|list\|set\|anim\|link>` | Move changes: damage, speed, animations, whole moves (alone = status) |
| `fh_oldmoves` | `<1\|0>` | Your hero's moves from the game's launch (the 12 launch heroes) |
| `fh_npcmoves` | `<guardian\|captain\|king\|0>` | Your hero fights like the Breach guardian, a captain or the commander |
| `fh_apollyon` | `<1\|0\|sword beta\|sword story>` | Your Warden is Apollyon, the boss of the story; sword beta (normal) or sword story: which of her two swords |

### Modes

| Command | What follows | What it does |
|---|---|---|
| `fh_arcade` | `<quest name\|0>` | Custom arcade quest on the Weekly card (0 = real weekly) |
| `fh_arcadecoop` | `<1\|0>` | Host arcade quests as LAN-joinable co-op (1 = on, 0 = off) |
| `fh_storycoop` | `<1\|0>` | Host story missions as LAN-joinable co-op (1 = on, 0 = off) |
| `fh_storyunlock` | `<1\|0>` | Every mission of the story is open (saved); 0 = as you finish them, from the next start |
| `fh_gamemode` | `<name\|0>` | A game mode of a mod (host): &lt;name> or 0, alone = list |
| `fh_prop` | `<add\|move\|tilt\|link\|remove> <name\|number\|all> <x y z heading size>` | Objects in a running match (host): add &lt;name>, move, tilt, link, remove &lt;n \| all>, list, save, load |

### Sound

| Command | What follows | What it does |
|---|---|---|
| `fh_maxvoices` | `<32-1024\|auto\|0>` | Sounds playing at once (auto = more with bigger teams, 0 = normal 64) |
| `fh_soundlimits` | `<auto\|global\|all\|none\|0>` | Limit of equal sounds: auto = raised in big matches, 0 = the game's own |
| `fh_soundthreshold` | `<-96 to 0\|default>` | Quieter sounds than this (dB) are silent, normal -48 |
| `fh_soundducking` | `<auto\|1\|0>` | 0 = the announcer no longer quietens the fight; auto = off in big matches |

### Other

| Command | What follows | What it does |
|---|---|---|
| `fh_overlay` | `<page>` | The Unchained window, or one page: settings, moves, gear, modifiers, looks, arcade |
| `fh_menu` | `<singleplayer\|multiplayer>` | Reopen the singleplayer (default) or multiplayer menu when the map shows no buttons |
| `fh_menuscene` | `<number\|0\|list>` | The menu map's decorations and music of a live event, from the next start (list = all) |
| `fh_modlist` |  | The loaded mods, and the ones that failed |
| `fh_console` | `<1\|0>` | Allow opening this console (1 = on, 0 = off; saved) |
| `fh_consolekey` | `<key\|default>` | Key that opens this console, e.g. shift+` or f10 (default = `; saved) |
| `fh_devnames` | `<1\|0>` | Readable World Locations in the dev Create Match menu |
| `fh_location` |  | Lists the World Locations of the dev Create Match menu |

### More

| Command | What follows | What it does |
|---|---|---|
| `fh_storyhero` | `<hero\|0>` | Play the story with another hero, with your own gear (until you close the game) |
| `fh_help` |  | All commands; fh_help &lt;command> = what it does |

## Every form

The commands above that can be written in more than one way, and the ones of the mods.

| Write | What it does |
|---|---|
| `fh_help` | all commands, in groups |
| `fh_help <command>` | what one does; the fh_ can be left out |
| `fh_teamsize <team> <0-32>` | that team's players (team 1 to 4); 0 = as fh_maxplayers says |
| `fh_teamsize 0\|clear` | all teams normal again |
| `fh_bots add <team> [how many]` | random bots |
| `fh_bots add <team> <character>` | a certain one; a part of the name is enough |
| `fh_bots remove <team> [how many]` | the newest ones that were added leave |
| `fh_bots change <name>` | that bot leaves, another random one comes |
| `fh_bots kinds [text]` | the characters that can come |
| `fh_bots soldier <team> <kind>` | a soldier 4 m in front of you |
| `fh_bots soldier <team> count\|kill` | how many are alive in that team; all of them fall |
| `fh_startdelay <0-300>` | seconds, 0 = off. "auto" is an old setting that isn't needed any more |
| `fh_mods add <name> [1-3] [who] [life]` | a modifier; 1-3 = its strength; who = all, players, bots, team1 to team4 or a player's name; life = only until that fighter dies |
| `fh_mods remove <name> [who]` | takes it off the list (rm and del do the same) |
| `fh_mods clear` | empties the list (off does the same) |
| `fh_mods on [who]` | what the fighters really have on now, whoever gave it |
| `fh_mods save <name>` | the list becomes a preset |
| `fh_mods load <name>` | takes a preset |
| `fh_mods delete <name>` | deletes a preset |
| `fh_mods presets` | the names of the presets |
| `fh_mods nostory 1\|0` | 1 = the list stays out of the story and the arcade (saved, normal); 0 = it is used there too |
| `fh_mods icons 1\|0` | 1 = more than 4 modifiers take turns over a fighter (saved); 0 = 4 icons, as in the game (normal) |
| `fh_teleport <who> to <whom>` | one hero to another; who = a part of the name, or me |
| `fh_teleport <who> <x> <y> <z>` | to a place; fh_fighters shows places |
| `fh_emote <name>` | an emote by its name or a part of it |
| `fh_emote 1-4` | one of the equipped ones |
| `fh_emote list` | all of your hero's emotes |
| `fh_movelog 1\|all\|0` | yours (mine does the same), everyone's, off |
| `fh_movelog watch <seconds>` | the last moves with their ids go into save\last_moves.txt (OfflineTool's Moves tab asks for it) |
| `fh_gear [hero] max [rows]` | everything at its most; rows = the perks, e.g. 1,2,4 |
| `fh_gear [hero] perks <rows>\|auto` | perk rows 1 to 7, top to bottom: 1,2,4, or with values 1:700,4:600 |
| `fh_gear [hero] gearlevel <25-30>` | the level of the gear |
| `fh_gear [hero] gearscore <150-180>` | the gear score |
| `fh_gear [hero] level <0-5>` | the upgrade level of the pieces |
| `fh_gear [hero] overcraft <0-4>` | the overcraft of the pieces |
| `fh_gear [hero] rarity <name>` | e.g. legendary |
| `fh_gear [hero] look <n>` | the look of the pieces |
| `fh_gear [hero] rep <0-99>` | the reputation |
| `fh_gear [hero] herolevel <1-20>` | the hero's level |
| `fh_gear [hero] <piece> <setting> <value>` | one piece only: helm, chest, arms, weapon1, weapon2, weapon3; e.g. helm look 7, helm perks 1,4 |
| `fh_gear [hero] pieces <1-30>` | so many of each part to choose from on the gear screen; one part only: fh_gear helm pieces 4 |
| `fh_gear [hero] helm 2 <setting> <value>` | the second helm: its look, perks, level, rarity, overcraft |
| `fh_gear [hero] 0\|1\|reset` | back to normal, on again, forget the settings |
| `fh_gear help` | the same list in the game. Without a hero: the one whose gear screen was open last; all = every hero. Saved in save\gear.ini |
| `fh_looks 1\|0` | mixed looks on or off (saved); choose them in fh_overlay looks |
| `fh_looks <hero> <piece> <look id>\|0` | one piece from another hero: helm, chest, arms, weapon, weapon1 to weapon3; 0 = normal |
| `fh_looks <hero> 0` | all pieces of that hero normal again |
| `fh_looks list` | writes all looks with their ids into looks_list.txt |
| `fh_looks reload` | reads save\mixed_looks.ini again |
| `fh_ornament <hero> <0-4> id <number>` | an extra ornament (1 to 4), also from another hero; numbers: ornaments_list.txt. 0 = the equipped one. Part of Mixed looks (fh_looks 1) |
| `fh_ornament <hero> <0-4>\|helmet x\|y\|z <mm>` | move it: to the side, forward, up. helmet: the helmet of this hero |
| `fh_ornament <hero> <0-4>\|helmet size <10-500>` | its size in percent |
| `fh_ornament <hero> <0-4>\|helmet turn\|tilt\|roll <degrees>` | turn it |
| `fh_ornament <hero> <0-4> off\|reset` | take it off; reset: place, size and turns back to normal |
| `fh_ornament list` | writes ornaments_list.txt: number, name, heroes |
| `fh_move reload` | reads the files in FHUnchained\movesets again |
| `fh_move list` | the changes that are on |
| `fh_move 1\|0` | all your changes on or off (saved; they are kept). In a LAN session the host's count |
| `fh_move fields` | the names of the values that can be changed |
| `fh_move set ability\|move <id> <field> <value>` | changes one value until the game closes |
| `fh_move unset ability\|move <id> [field]` | back to the game's value |
| `fh_move anim <move id> <other move id>` | it plays the other move's animation |
| `fh_move unanim <move id>` | its own animation again |
| `fh_move copy <copy id> <move id> [chain <move id>] [react]` | a private copy of a move |
| `fh_move add <in move> <move to start> <button> [start end]` | a button starts another move. Buttons: light, heavy, guardbreak, zone, dodge, feint, light_l, light_r, light_t, heavy_l, heavy_r, heavy_t, block, emote, sprint, none |
| `fh_move moveset <root set> <other root set>` | every move of another hero |
| `fh_move effects` | what a hit can leave behind (bleeding, fire), for fh_move set ability &lt;id> effect &lt;number> |
| `fh_move voice <move id> other\|shout\|off` | what is heard with a move |
| `fh_move uncopy\|unmoveset\|unvoice <id>` | without it again; a button: unadd and the same words |
| `fh_move replace <move id> <other move id>` | the whole other move instead |
| `fh_move unreplace <move id>` | its own move again |
| `fh_move links <move id>` | where the move can go on, with numbers |
| `fh_move link <move id> <other move id> <n> [start end]` | a copy of the other move's link n, open from frame start to end |
| `fh_move unlink <move id> [<other move id> <n>]` | takes such copies away |
| `fh_npcmoves guardian\|captain\|king\|0` | the Breach guardian, a captain, the Breach commander, off |
| `fh_storyhero <hero>\|0` | for example fh_storyhero Raider; 0 = every mission has its own hero again. From the next mission on |
| `fh_apollyon 1\|0` | your Warden is Apollyon from the next match on, or not |
| `fh_apollyon sword beta\|story` | which of her two swords; beta is the normal one |
| `fh_arcade <quest name>` | your quest on the Weekly card |
| `fh_arcade 0` | the real weekly quest (off does the same) |
| `fh_gamemode <name>` | that mode in the next match: survival, prophunt, lastman, cardduel, or one of another mod |
| `fh_gamemode 0` | the normal game |
| `fh_prop add <name> [size]` | an object 3 m in front of you |
| `fh_prop add <name> <x> <y> <z> [heading] [size] [0-6] [back] [right]` | an object at a place. 0-6: 0 only seen, 1 solid, 2 spikes, 3 fire, 4 wall, 5 breaks under who stands on it, 6 usable (see usable) |
| `fh_prop move <n> <x> <y> <z> [heading] [size] [back] [right]` | puts it somewhere else; back and right = tilted, in degrees |
| `fh_prop tilt <n> <back> <right>` | tilts it, in degrees (ladders stay upright) |
| `fh_prop link <lever> <n>` | what a lever moves; 0 = whatever is nearest |
| `fh_prop usable 1\|0` | placed ballistas, levers and pit covers can be used (saved). Unfinished and normally 0: their icons can hang in the air. Not on a LAN |
| `fh_prop remove <n>\|all` | takes one or all away |
| `fh_prop list [text]` | the names of the objects |
| `fh_prop save <file>` | what is placed becomes a layout in FHUnchained\maps |
| `fh_prop load <file>` | puts a layout into the match |
| `fh_soundlimits auto\|global\|all\|none\|0` | auto = raised in big matches; global = raised, but not those per fighter; all = all raised; none = no limits, for tests; 0 = the game's own |
| `fh_overlay [settings\|moves\|gear\|modifiers\|looks\|arcade]` | opens the window, or that page of it |
| `fh_menuscene <number>\|0` | one of the event decorations, or none, from the next start (saved) |
| `fh_menuscene list` | their numbers and names |
| `fh_cardduel` | the cards picked in this match |
| `fh_cardduel preview` | shows the screen with the cards; the pick does nothing |
| `fh_emotewheel` | opens the wheel |
| `fh_emotewheel key <key>` | its key: f1 to f12, a letter, mouse4 or mouse5 (saved) |
| `fh_emotewheel pad <buttons>` | its buttons on a controller, e.g. l3+r3 (saved) |
| `fh_lastman time <1-120>` | minutes of a round |
| `fh_lastman marker 1\|0` | 1 = the last ones are marked when they are far away (saved) |
| `fh_prophunt hide <3-300>` | seconds to hide |
| `fh_prophunt hunt <10-1800>` | seconds to find them |
| `fh_prophunt shout <5-600>` | the props shout every so many seconds |
| `fh_prophunt seeker random\|me\|bot\|<name>` | who seeks in the next round |
| `fh_prophunt key roll\|freeze\|shout <key>` | another key, a letter or a digit (saved) |
| `fh_survival players <2-16>` | room for that many players in team 1 from the next match on; everybody chooses team 1 |
| `fh_survival start\|stop` | starts or ends it in the running match (host) |
| `fh_survival next` | the next wave, while the shop is open |
| `fh_survival marker 1\|0` | 1 = the last enemies are marked when they are far away (saved) |
| `fh_movetweak <hero> <move> <field> <value>` | changes a value |
| `fh_movetweak <hero> <move> get <field>` | its value now and the game's own |
| `fh_movetweak <hero> <move> anim <other hero> <other move>` | the other move's animation |
| `fh_movetweak <hero> <move> feint\|links\|reset` | it can be feinted; where it can go on; back to normal |
| `fh_movetweak list <hero> [text]` | his attacks |
| `fh_movetweak reset` | every change made by mods is back to normal |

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

## Game modes and mods

These come from the mods in `FHUnchained\mods` that belong to the package. A mode: `fh_gamemode <name>` on the host, then the next match; `fh_gamemode 0` = normal again.

| Command | What follows | What it does |
|---|---|---|
| `fh_cardduel` | `<preview>` | Card duel: picks so far; fh_cardduel preview shows the cards screen |
| `fh_emotewheel` | `<key f5\|pad l3+r3>` | Any emote of your hero on a wheel (F5, controller L3+R3); key &lt;f5, mouse4> or pad &lt;l3+r3> changes it |
| `fh_lastman` | `<time 10\|marker 1>` | Last man standing: status; time &lt;minutes> of a round; marker 1 = mark the last ones |
| `fh_mapedit` |  | Map editor: fly over the map and put objects of the game into the running match |
| `fh_prophunt` | `<hide\|hunt\|shout\|seeker\|key>` | Prop hunt: status; hide, hunt, shout &lt;seconds>, seeker random \| me \| bot \| &lt;name>, key ... |
| `fh_survival` | `<players 8\|start\|stop\|next\|marker 1>` | Survival game mode: players 8 (room for 8 in team 1) \| start \| stop \| next (wave) \| marker 1 (mark far enemies) \| status |

Only in the modding kit, as examples with source (`FHUnchained\sdk\examples`):

| Command | What follows | What it does |
|---|---|---|
| `fh_bossmode` | `<1\|0>` | your hero fights with the Breach guardian's moves and Mixed looks is on |
| `fh_killfeed` | `<1\|0>` | kills, feats and your health on screen, top right |
| `fh_healonkill` | `<0-1000>` | whoever kills a hero is healed by this much, 0 = off (host) |
| `fh_imagedemo` |  | Open the example page with a mod's own pictures (mod API 6) |
| `fh_movetweak` | `<hero move field value>` | Change a hero's move by name (damage, speed, animation, ...) |
| `fh_movewatch` | `<1\|0>` | Which move each hero is doing (1 = print every move) |
| `fh_optionsdemo` |  | Open the example page made of the game's Options page pieces (mod API 5) |
| `fh_randmodcards` |  | Show 5 random modifier cards; the one you pick is applied to you |

## Bots: who can come

In a running match, on the host. Everybody in a LAN match sees them.

| Command | What it does |
|---|---|
| `fh_bots add 2` / `fh_bots add 2 3` | one random bot / three of them for team 2 |
| `fh_bots add 2 Arcade_Guardian_Knight` | a certain character for team 2. A part of the name is enough: `fh_bots add 2 Ragnar` (the first one that has it) |
| `fh_bots remove 2` / `fh_bots remove 2 3` | the newest one / three added with `add` leave team 2 |
| `fh_bots change <name>` | that bot leaves, another random one comes |
| `fh_bots kinds [text]` | the names below, in the game |
| `fh_bots soldier 2 captain` | a soldier 4 m in front of you, see below; `count` = how many are there, `kill` = all of the team fall |
| `fh_bots` | how many were added |

He comes after a few seconds, because he has to be loaded first; on a LAN when every PC has him. In Elimination `fh_keepround -1` keeps the round going meanwhile (`fh_keepround 0` = normal).

### Bosses of the arcade

Rank 1 is the weakest, 3 the strongest.

| Boss | Faction and kind | Names |
|---|---|---|
| Gudmundr | Viking, Tank | `Arcade_Boss_Gudmundr_Viking_Tank_Rank1`<br>`Arcade_Boss_Gudmundr_Viking_Tank_Rank2`<br>`Arcade_Boss_Gudmundr_Viking_Tank_Rank3` |
| Holden Cross | Knight, Hybrid | `Arcade_Boss_HoldenCross_Knight_Hybrid_Rank1`<br>`Arcade_Boss_HoldenCross_Knight_Hybrid_Rank2`<br>`Arcade_Boss_HoldenCross_Knight_Hybrid_Rank3` |
| Iori, in armour | Samurai, Assassin | `Arcade_Boss_IoriArmor_Samurai_Assassin_Rank1`<br>`Arcade_Boss_IoriArmor_Samurai_Assassin_Rank3` |
| Iori, without armour | Samurai, Assassin | `Arcade_Boss_IoriNaked_Samurai_Assassin_Rank2`<br>`Arcade_Boss_IoriNaked_Samurai_Assassin_Rank3` |
| Kizan | Samurai, Tank | `Arcade_Boss_Kizan_Samurai_Tank_Rank1`<br>`Arcade_Boss_Kizan_Samurai_Tank_Rank2`<br>`Arcade_Boss_Kizan_Samurai_Tank_Rank3` |
| Mercy | Knight, Assassin | `Arcade_Boss_Mercy_Knight_Assassin_Rank1`<br>`Arcade_Boss_Mercy_Knight_Assassin_Rank2`<br>`Arcade_Boss_Mercy_Knight_Assassin_Rank3` |
| Ragnar | Viking, Champion | `Arcade_Boss_Ragnar_Viking_Champion_Rank1`<br>`Arcade_Boss_Ragnar_Viking_Champion_Rank2`<br>`Arcade_Boss_Ragnar_Viking_Champion_Rank3` |
| Ranja | Samurai, Champion | `Arcade_Boss_Ranja_Samurai_Champion_Rank1`<br>`Arcade_Boss_Ranja_Samurai_Champion_Rank2`<br>`Arcade_Boss_Ranja_Samurai_Champion_Rank3` |
| Runa | Viking, Hybrid | `Arcade_Boss_Runa_Viking_Hybrid_Rank1`<br>`Arcade_Boss_Runa_Viking_Hybrid_Rank2`<br>`Arcade_Boss_Runa_Viking_Hybrid_Rank3` |
| Seijuro | Samurai, Assassin | `Arcade_Boss_Seijuro_Samurai_Assassin_Rank1`<br>`Arcade_Boss_Seijuro_Samurai_Assassin_Rank2`<br>`Arcade_Boss_Seijuro_Samurai_Assassin_Rank3` |
| Siv | Viking, Assassin | `Arcade_Boss_Siv_Viking_Assassin_Rank1`<br>`Arcade_Boss_Siv_Viking_Assassin_Rank2`<br>`Arcade_Boss_Siv_Viking_Assassin_Rank3` |
| Stone | Knight, Tank | `Arcade_Boss_Stone_Knight_Tank_Rank1`<br>`Arcade_Boss_Stone_Knight_Tank_Rank2`<br>`Arcade_Boss_Stone_Knight_Tank_Rank3` |

### Guardians

- `Arcade_Guardian_Knight`
- `Arcade_Guardian_Samurai`
- `Arcade_Guardian_Viking`

### Guests, event and story characters

- `Arcade_ACEvent_Cesare`
- `Arcade_ACEvent_Ezio`
- `Arcade_CampaignCharacter_Fujikyo_Rank2`
- `Arcade_CampaignCharacter_Ranja_Rank2`
- `Arcade_CampaignCharacter_Teramori_Rank2`
- `Arcade_F_Chinese_DLC5_Bodyguard_Rank1`
- `Arcade_F_Chinese_DLC5_Bodyguard_Rank2`
- `Arcade_F_Chinese_DLC5_Bodyguard_Rank3`
- `Arcade_F_Chinese_H026Betrayer_Rank2`
- `Arcade_F_Chinese_H026Betrayer_Rank3`
- `Arcade_HareMaster_BlackPrior_Rank3`
- `Arcade_M_Chinese_H026Betrayer_Rank2`
- `Arcade_M_Chinese_H026Betrayer_Rank3`
- `GME_Y2_W3_Apollyon_Knight_Champion`
- `GMEPOP_DarkPrince_Rank3`
- `GMES25_W1_Apollyon_Knight_Champion`
- `GMES25_W2-3_Apollyon_Knight_Champion`

### Soldiers

For `fh_bots soldier <team> <kind>`: `sergeant`, `captain`, `captain_guard`, `archer`, `pikeman`

## Developer commands

Hidden: they work, but `fh_help` and the suggestions don't show them. They are for making mods and for tests, last until the game closes at most, and can confuse a match or crash the game. Each alone usually shows how it is used.

### In a match (the host; what a mod does, by hand)

| Command | What follows | What it does |
|---|---|---|
| `fh_boosts` | `<number> me` / `<number> <x> <y> <z>` | the map's boosts (attack, shield, health, speed); moves one |
| `fh_fighter` | `rule <who> <rule> 1\|0\|-1` / `hide <who> 1` / `look <who> <object> [size]` / `voices <who> [play <n>\|cry <n>]` | one fighter: his rules, unseen, disguised as an object, his voice lines |
| `fh_fighter` | `line <who> <rrggbbaa> [ms]` / `mute <who> 1\|0` / `health <who> <most>` / `jump <who> <x> <y>` / `kill <who>` / `win <team>` | an outline, no sounds from him, his full health, a jump, his fall, the end of the round |
| `fh_fighter` | `objects [part]` / `at <who>` / `block <mask>` / `press <mask> <ms>` | the map's own objects (into the log), where his object is, keys taken away, keys nobody pressed |
| `fh_feat` | `<who> <feat> [slot 1-4]` / `list [text]` / `slots` / `lock 1\|0` / `allow 1\|0` / `place <who> <slot> <at whom>` | gives any feat of the game; only given feats work (`lock`); feats in every mode (`allow`) |
| `fh_move` | `link <move> <from move> <n> [start end]` / `unlink <move>` / `links <move>` / `linkwatch` | copies of other moves' links (where a move can go on); the other words of `fh_move` are under [Every form](#every-form) |
| `fh_ffa` | `1` / `0` | everyone against everyone in this match |
| `fh_keepround` | `<team>` / `-1` / `0` | that team (-1 = nobody) can't win the round; 0 = normal |
| `fh_timer` | `<seconds>` | the round's time |
| `fh_respawn` | `<who>` | a fallen hero comes back |
| `fh_rule` | `<name> 1\|0\|-1` | a rule of the mode for this match, -1 = as the mode has it. The names are below |
| `fh_hud` | `round <text>` / `timer <text>` / `score <0\|1> <n>` / `side <0\|1\|-1\|2> <name>` / `hide\|show <1-8>` / `reset` | texts and parts of the game's HUD |
| `fh_camera` | `<x> <y> <z> <heading> <pitch> [fov]` / `0` | the camera somewhere else |

### Starting matches without the menus

| Command | What follows | What it does |
|---|---|---|
| `fh_match` | `<mode> [map number]` / `list [text]` / `hero <id>` / `0` | the next Hero Tactics is another mode; start it with `fh_flow HeroTactics` |
| `fh_flow` | `<message>` / `list [text]` | posts one of the game's own menu messages |
| `fh_autostart` |  | the "press start" screen goes on by itself, once |
| `fh_worlds` |  | writes the maps behind the dev Create Match menu to the log |

### LAN tests

| Command | What follows | What it does |
|---|---|---|
| `fh_lan` | `join [seconds]` / `team` / `pick <team>` / `leave` | joins the match on the LAN, chooses a team, leaves |
| `fh_lan` | `report 1\|0` | when two PCs differ, the game writes what was in that step (`fh_snap_<ms>.xml`) |
| `fh_lan` | `lag <ms> [more]` / `0` | what this PC sends leaves that much later, as over a slow Wi-Fi. Off unless you type it |
| `fh_lan` | `slow <seconds>` / `runs 1\|0` / `keep 1\|0` / `trace 1\|0` | this PC loads characters slowly; order of the simulation's steps into `fh_runs.txt`; without keep.c; packets of the match search into the log |

### Input for tests

| Command | What follows | What it does |
|---|---|---|
| `fh_pad` | `<x> <y> [buttons hex] [ms] [lt] [rt] [rx ry]` | a controller made up by the DLL: sticks -100 to 100, triggers 0 to 255 |
| `fh_input` | `light\|heavy\|zone <l\|r\|t> [ticks]`, `feint`, `dodge`, `guardbreak`, `walk <deg>`, `wait <ticks>`, `lock 1\|0`, `guard <l\|r\|t\|0>`, `0` | moves of your own hero, step by step. Only on this PC: not in LAN matches |
| `fh_input` | `parry 1\|3\|0` / `feat <1-4>` | with `lock 1`: parries the locked enemy's attacks by itself, 3 = only holds the guard on the right side; uses a feat |
| `fh_uikey` | `<key> [ms]` | a key or the mouse for the Unchained windows only |
| `fh_shot` | `[path]` | saves the next frame as a .bmp |

### Looking inside

| Command | What follows | What it does |
|---|---|---|
| `fh_fxlog` | `1\|2\|0` | effects and sounds go to `fh_fx.txt`; 2 = also a picture of every parry |
| `fh_prop` | `probe [<n>\|grid\|side\|step\|line\|walls <text>]` | what the fight's checks of the ground and the walls hit, into the log |
| `fh_profile` | `[seconds] [ms]` | measures what costs time, into `fh_profile.txt`; with `ms` only in frames that took longer than that |
| `fh_matchwatch` | `1\|0` | who changes the phase of the match, into the log |
| `fh_revengetest` | `[ms]` | the guard against the game's big match crash: how often it was needed |
| `fh_clothfix` | `1\|0\|check` | the faster cloth physics (`fast_cloth` in offline.ini) |
| `fh_hwwatch` | `<address hex> [1\|2\|4\|8] [w\|rw]` / `status` / `0` | who writes to this address |
| `fh_loadset` | `<id hex>` / `list` / `release` | loads an object of the game's data. A wrong id can crash the game |
| `fh_rootset` | `<id hex>` / `reset` | your hero gets this moveset (load it with fh_loadset first) |

### Hidden words of other commands

| Write | What it does |
|---|---|
| `fh_apollyon lan` | on, the LAN way, also alone |
| `fh_ornament now` | the extra and changed ornaments that stand on this PC now |
| `fh_ornament reload` | reads save\ornaments.ini again |
| `fh_looks check <hero>` | what the hero's loadouts get, to compare |
| `fh_feat info <feat>` | its description and the numbers of its pictures |
| `fh_feat anim 0\|1\|2\|3` | given feats with the move of a hero who has them: 0 = without, 1 = normal, 2 = every condition once into the log, 3 = the LAN way, also alone |
| `fh_feat carrier <feat number>\|0` | takes the move of that feat for all of them; 0 = chosen as usual |
| `fh_flow order <file id hex> <order id hex> [difficulty]` | starts a story mission or arcade quest by its number |
| `fh_arcade /play` | what the button of the Weekly card does |
| `fh_bots soldierlan 1\|0` | soldiers come the LAN way, also alone |
| `fh_npcmoves test <id hex>` | the moves of any moveset of the game |
| `fh_revengetest <ms> noguard` | without the guard: the game can crash |
| `fh_spectate next\|prev` | while you are fallen: watch the next or the one before |
| `fh_storycoop start` | the host: everybody is in, start the mission (as Start the mission in the waiting room) |
| `fh_storycoop 2` | a test mode |
| `fh_mods icons time` | measures the icons for 5 seconds, into the log |
| `fh_move linkwatch <move id>\|show\|0` | which links of a move the game checks while it plays, into the log |
| `fh_input probe` | your fighter and the step builder's counters |
| `fh_loadset dump` | what is held from now on goes to analysis\held.txt |
| `fh_fighter event <who> <sound id>` | a sound at him |
| `fh_fighter voices <who> all\|cries` | plays all his lines, or all cries, one after the other |
| `fh_fighter steps <n>` | the next n steps of a jump go to the log |
| `fh_fighter click` | puts down a feat that is being aimed, as the click does |
| `fh_prop parts [text]` | how many objects the map has, and the nearest one that can be placed |
| `fh_prop size <n>` | how big a placed one is, and its box |
| `fh_prop watch [seconds]` | the match's objects are written for OfflineTool's Map editor tab that long (30, at most 120) |
| `fh_prop lan 1\|0` | objects come the LAN way, also alone |
| `fh_prop whole 0\|1\|2` | 1 = never out of the picture, 2 = the picture test without turning: to compare |
| `fh_prop all 1\|0` | the next objects come with everything they link to (for tests) |
| `fh_prop numbers 1\|0` | numbers for the fight that are the same on every PC; 0 = the game's own |
| `fh_prop sum` | what a fighter's sum is made of while you stand on an object, into the log |
| `fh_prop sums` | measures for 5 seconds what those numbers cost, into the log |
| `fh_survival wave <n>` | the number of the next wave, while the shop is open |
| `fh_survival points <n>` | more points |
| `fh_survival safe 1\|0` | the players are healed all the time |
| `fh_survival killall` | every enemy of the wave falls |
| `fh_survival offers [player]` | what the shop has for that player number |
| `fh_survival buy <offer> [player]` | buys it |
| `fh_survival ready <player>` | that player is done with the shop |
| `fh_survival fall <player>` | that player falls |
| `fh_survival players` | the players with their numbers |
| `fh_survival mates 1\|0` | the team's bots count as players |
| `fh_survival marks 1\|0` | every enemy is marked |
| `fh_survival demo [shop]` | a made-up wave or shop, for a look at the page |
| `fh_prophunt roll\|freeze\|say\|jump` | what the keys do |
| `fh_prophunt objects` | the objects the props can be on this map, into the log |

### Diagnostic

| Command | What follows | What it does |
|---|---|---|
| `fh_holdround` | `<1\|2\|0>` | Hold the round end: 1 = winner standing, 2 = in the pause, 0 = release |
| `fh_phasewatch` | `<1\|0>` | Log round phase changes and what changes them: 1 = on, 0 = off |
| `fh_soundlog` | `<count\|0>` | Log the next n sound events the game plays (0 = off) |
| `fh_soundplay` | `<sound id>` | Play a sound event seen by fh_soundlog: fh_soundplay &lt;id> |

## Rules for fh_rule and fh_fighter

`fh_rule <name> 0` switches one off for the whole match, `fh_fighter rule <who> <name> 0` for one fighter; 1 = on, -1 = as the mode has it.

`AllowAimedAt`, `AllowAttackChains`, `AllowBalance`, `AllowBoostCP`, `AllowBounty`, `AllowBrace`, `AllowCanRevive`, `AllowCaptureCP`, `AllowCheat`, `AllowChipDamageReceived`, `AllowCommunication`, `AllowConsumeFeatCharges`, `AllowDeflect`, `AllowDodge`, `AllowDuelMode`, `AllowEmote`, `AllowFeats`, `AllowFeint`, `AllowFinishKillDowned`, `AllowFinishKillRespawnPenalty`, `AllowGuardBreak`, `AllowHealth`, `AllowHold`, `AllowInspire`, `AllowInteraction`, `AllowLadder`, `AllowLightAttack`, `AllowLock`, `AllowLockTarget`, `AllowLockedOn`, `AllowLockedOnOnlyFrom`, `AllowMelee`, `AllowMovement`, `AllowParry`, `AllowRespawn`, `AllowRevenge`, `AllowRevengeGiven`, `AllowRevive`, `AllowRoll`, `AllowRope`, `AllowRun`, `AllowSnappedOn`, `AllowSpecials`, `AllowSprint`, `AllowStackCaptureRateCP`, `AllowStanceChange`, `AllowStrongAttack`, `AllowThrow`, `AllowUpgradeCP`, `AllowWallHit`, `AllowZoneAttack`

## Feats for fh_feat

`fh_feat <who> <feat> [slot 1-4]` gives a feat to a hero in a match you host, e.g. `fh_feat me FEAT00026_DoomBanner 4`. Write the name in the first column exactly like that (the game has some with a space or a spelling mistake in them). The name from the game's menus works too, in the game's language: `fh_feat list <text>` shows both. The last column is only the first one in plain words.

Any feat works on any hero, in a mode that has feats; `fh_feat allow 1` allows them in every mode, `fh_feat lock 1` leaves only the given ones.

### Hero feats

| Feat | Hero | In words |
|---|---|---|
| `FEAT00001_ArrowStorm` |  | Arrow Storm |
| `FEAT00002_ArrowStrike` |  | Arrow Strike |
| `FEAT00003_AutoRevive` |  | Auto Revive |
| `FEAT00004_Battlecry` |  | Battlecry |
| `FEAT00005_BearTrap` |  | Bear Trap |
| `FEAT00006_StunTrap` |  | Stun Trap |
| `FEAT00007_Catapult` |  | Catapult |
| `FEAT00008_FiatLux` |  | Fiat Lux |
| `FEAT00009_Unblockable` |  | Unblockable |
| `FEAT00010_SharpenBlade` |  | Sharpen Blade |
| `FEAT00011_IgneusImber` |  | Igneus Imber |
| `FEAT00012_PugnoMortis` |  | Pugno Mortis |
| `FEAT00013_FearItself` |  | Fear Itself |
| `FEAT00014_ChillingStare` |  | Chilling Stare |
| `FEAT00015_Berzerker` |  | Berserker |
| `FEAT00016_Bloodlust` |  | Bloodlust |
| `FEAT00017_BodyCount` |  | Body Count |
| `FEAT00018_Boleadoras` |  | Boleadoras |
| `FEAT00019_BountyHunter` |  | Bounty Hunter |
| `FEAT00020_CenturionsMarch` |  | Centurion's March |
| `FEAT00021_ChampionsAura` |  | Champion's Aura |
| `FEAT00022_ComeAtMe` |  | Come at Me |
| `FEAT00023_Conqueror` |  | Conqueror |
| `FEAT00024_Crossbow` |  | Crossbow |
| `FEAT00025_Deadly_Gladiator` |  | Deadly Gladiator |
| `FEAT00025_Deadly_Ronin` |  | Deadly Ronin |
| `FEAT00025_Deadly_Valkyrie` |  | Deadly Valkyrie |
| `FEAT00025_Deadly_WarlordOldMaster` |  | Deadly Warlord Old Master |
| `FEAT00026_DoomBanner` |  | Doom Banner |
| `FEAT00027_FastRecovery` |  | Fast Recovery |
| `FEAT00028_FireFlask` |  | Fire Flask |
| `FEAT00029_FireTrap` |  | Fire Trap |
| `FEAT00030_FireBow` |  | Fire Bow |
| `FEAT00031_FleshWound_Huntress` |  | Flesh Wound Huntress |
| `FEAT00031_FleshWound_Warlord` |  | Flesh Wound Warlord |
| `FEAT00032_Fury` |  | Fury |
| `FEAT00033_HandAxe` |  | Hand Axe |
| `FEAT00034_HardToKill` |  | Hard to Kill |
| `FEAT00035_HarshJudgment` |  | Harsh Judgment |
| `FEAT00036_Haymaker_Centurion` |  | Haymaker Centurion |
| `FEAT00036_Haymaker_Gladiator` |  | Haymaker Gladiator |
| `FEAT00037_HealOnBlock` |  | Heal on Block |
| `FEAT00038_Inspire` |  | Inspire |
| `FEAT00039_IronLungs` |  | Iron Lungs |
| `FEAT00040_Javelin` |  | Javelin |
| `FEAT00041_Juggernaut` |  | Juggernaut |
| `FEAT00042_Kiai` |  | Kiai |
| `FEAT00043_Kunai` |  | Kunai |
| `FEAT00044_LastLaugh` |  | Last Laugh |
| `FEAT00045_YamaUba` |  | Yama Uba |
| `FEAT00045_YamaUba_S35` |  | Yama Uba Season 35 |
| `FEAT00046_WinnersAdvantage` |  | Winner's Advantage |
| `FEAT00047_Uninteruptible` |  | Uninterruptible |
| `FEAT00048_ToughAsNails` |  | Tough as Nails |
| `FEAT00049_Tireless` |  | Tireless |
| `FEAT00050_ThrowingAxe` |  | Throwing Axe |
| `FEAT00051_ThrowFarther` |  | Throw Farther |
| `FEAT00052_ThickSkin` |  | Thick Skin |
| `FEAT00053_HealOnRevenge` |  | Heal on Revenge |
| `FEAT00054_Takedown` |  | Takedown |
| `FEAT00055_Stealth` |  | Stealth |
| `FEAT00056_Steadfast` |  | Steadfast |
| `FEAT00057_StalwartBanner` |  | Stalwart Banner |
| `FEAT00058_StaggeringBlow` |  | Staggering Blow |
| `FEAT00059_SpeedRevive` |  | Speed Revive |
| `FEAT00060_SpearStorm` |  | Spear Storm |
| `FEAT00061_SmokeBomb` |  | Smoke Bomb |
| `FEAT00062_SlipThrough` |  | Slip Through |
| `FEAT00063_Slippery` |  | Slippery |
| `FEAT00064_ShootingStars` |  | Shooting Stars |
| `FEAT00065_ShieldBasher` |  | Shield Basher |
| `FEAT00066_SecondWind` |  | Second Wind |
| `FEAT00067_Scout` |  | Scout |
| `FEAT00068_Rush` |  | Rush |
| `FEAT00069_Passive_DamageBoostOnDamageReceived` |  | Damage Boost on Damage Received (passive) |
| `FEAT00070_RoarOfTheCrowd` |  | Roar of the Crowd |
| `FEAT00071_RighteousDeflection` |  | Righteous Deflection |
| `FEAT00072_ExecutionersRespite` |  | Executioner's Respite |
| `FEAT00073_Regenerate` |  | Regenerate |
| `FEAT00074_PunchThrough` |  | Punch Through |
| `FEAT00075_Pugio` |  | Pugio |
| `FEAT00076_ProtectedRevive` |  | Protected Revive |
| `FEAT00077_Phalanx` |  | Phalanx |
| `FEAT00078_Nukekubi` |  | Nukekubi |
| `FEAT00079_NeptunesWrath` |  | Neptune's Wrath |
| `FEAT00080_NailBomb` |  | Nail Bomb |
| `FEAT00081_MoraleBooster` |  | Morale Booster |
| `FEAT00082_MarkedForDeath` |  | Marked for Death |
| `FEAT00083_LongBow` |  | Long Bow |
| `FEAT00083_LongBow_Highlander` |  | Long Bow Highlander |
| `FEAT00156_Passive_Knight_Champion_BodyCount_Rework` |  | Body Count Rework (passive) |
| `FEAT00157_Passive_Knight_Champion_FullHealthRevive` |  | Full Health Revive (passive) |
| `FEAT00158_Passive_Knight_Champion_AttDebuffOnBash` |  | Attack Debuff on Bash (passive) |
| `FEAT00159_Active_Knight_Champion_Catapult_Rework` |  | Catapult Rework |
| `FEAT00172_Active_ThrowingAxeCoolDownOnHit` |  | Throwing Axe Cool Down on Hit |
| `FEAT00173_Passive_HitTakenAttkAndMvSpeedIncrease` |  | Hit Taken Attack and Move Speed Increase (passive) |
| `FEAT00174_Active_SelfBuffEnhancedInfiniteStamina` |  | Self Buff Enhanced Infinite Stamina |
| `FEAT00175_Active_SelfBuffPreventDeath` |  | Self Buff Prevent Death |
| `FEAT00176_Active_PugioKickKnockDown` |  | Pugio Kick Knock Down |
| `FEAT00177_Passive_GBPunishUnbalance` |  | Guardbreak Punish Unbalance (passive) |
| `FEAT00178_Passive_AOEBuffDebuffOnEagleTalon` |  | Area Buff Debuff on Eagle Talon (passive) |
| `FEAT00179_Active_ShieldAndCleanseStatusEffects` |  | Shield and Cleanse Status Effects |
| `FEAT00180_Passive_SickleRainAttackBuff` |  | Sickle Rain Attack Buff (passive) |
| `FEAT00183_Active_ShootingStarsReworkedAOE` |  | Shooting Stars Reworked Area |
| `FEAT00184_Passive_NukekubiReworked` |  | Nukekubi Reworked (passive) |
| `H019_FEAT00096_Active_DamageOnMovementAoE` | Nuxia | Damage on Movement Area |
| `H019_FEAT00097_Passive_DamageBuff1v1` | Nuxia | Damage Buff 1v1 (passive) |
| `H019_FEAT00098_Bind_Slow` | Nuxia | Bind Slow |
| `H019_FEAT00099_Targeted_DamageOverTimeAoE` | Nuxia | Targeted Damage over Time Area |
| `H020_FEAT00084_Trap_Reveal` | Shaolin | Trap Reveal |
| `H020_FEAT00085_FightMove_TeleportBehindTarget` | Shaolin | Teleport Behind Target |
| `H020_FEAT00086_SelfCast_HealingAoEOnPoseAttacks` | Shaolin | Healing Area on Pose Attacks |
| `H020_FEAT00087_Targeted_TeleportToAlly` | Shaolin | Targeted Teleport to Ally |
| `H021_FEAT00088_AutoCast_RallyCall` | Tiandi | Rally Call |
| `H021_FEAT00089_GeneralDao_Active_Sacrifice` | Tiandi | General Dao Sacrifice |
| `H021_FEAT00090_AutoCast_FromTheBrink` | Tiandi | From the Brink |
| `H021_FEAT00091_AutoCast_Indomitable` | Tiandi | Indomitable |
| `H022_FEAT00092_Active_Isolator` | Jiang Jun | Isolator |
| `H022_FEAT00093_Active_OutnumberedDamageBuff` | Jiang Jun | Outnumbered Damage Buff |
| `H022_FEAT00094_Active_HealingBurst` | Jiang Jun | Healing Burst |
| `H022_FEAT00095_AutoCast_RegenStaminaPose` | Jiang Jun | Regen Stamina Pose |
| `H023_FEAT00100_RemoveShield` | Black Prior | Remove Shield |
| `H023_FEAT00101_Sacrifice_Shield` | Black Prior | Sacrifice Shield |
| `H023_FEAT00102_Alternate_Stance_Heal` | Black Prior | Alternate Stance Heal |
| `H023_FEAT00103_AOE_Damage_Prevention` | Black Prior | Area Damage Prevention |
| `H024_FEAT00104_ShieldArmorDuringExecutions` | Hitokiri | Shield Armor During Executions |
| `H024_FEAT00104_ShieldArmorDuringExecutions_S36` | Hitokiri | Shield Armor During Executions Season 36 |
| `H024_FEAT00105_MarkTeamHealOnExecute` | Hitokiri | Mark Team Heal on Execute |
| `H024_FEAT00106_ExecuteDamageReductionUntilExecuted` | Hitokiri | Execute Damage Reduction Until Executed |
| `H024_FEAT00107_HighDamageAttackExecuteOnKill` | Hitokiri | High Damage Attack Execute on Kill |
| `H025_FEAT00108_Passive_HealOnStaminaDamage` | Jormungandr | Heal on Stamina Damage (passive) |
| `H025_FEAT00109_Passive_HammerSlamFinisherBuff` | Jormungandr | Hammer Slam Finisher Buff (passive) |
| `H025_FEAT00110_Active_HammerThrowUnbalance` | Jormungandr | Hammer Throw Unbalance |
| `H025_FEAT00111_Active_AOE_Unbalance_Shockwave` | Jormungandr | Area Unbalance Shockwave |
| `H026_FEAT00112_ProjectileExtraDamageIfBurning` | Zhanhu | Projectile Extra Damage if Burning |
| `H026_FEAT00113_FireZoneProjectile` | Zhanhu | Fire Zone Projectile |
| `H026_FEAT00114_EnhanceDamage` | Zhanhu | Enhance Damage |
| `H026_FEAT00115_AOEBurnZones` | Zhanhu | Area Burn Zones |
| `H027_FEAT00116_PlagueGrenade` | Warmonger | Plague Grenade |
| `H027_FEAT00117_PlagueBlade` | Warmonger | Plague Blade |
| `H027_FEAT00118_DamageBuffVsPlague` | Warmonger | Damage Buff vs Plague |
| `H027_FEAT00119_HealVsPlagued` | Warmonger | Heal vs Plagued |
| `H028_FEAT00120_Active_SacrificeAOEHeal` | Gryphon | Sacrifice Area Heal |
| `H028_FEAT00121_Active_AttackDebuff` | Gryphon | Attack Debuff |
| `H028_FEAT00122_Active_Projectile_AOEHealOffTargetedEnemy` | Gryphon | Projectile Area Heal Off Targeted Enemy |
| `H028_FEAT00123_Active_AOE_HolyFireRing` | Gryphon | Area Holy Fire Ring |
| `H029_FEAT00124_Passive_LifestealAfterSuperiorBlock` | Kyoshin | Lifesteal after Superior Block (passive) |
| `H029_FEAT00125_Passive_BleedAfterSuperiorBlock` | Kyoshin | Bleed after Superior Block (passive) |
| `H029_FEAT00126_Active_BleedAndLifeStealOnHit` | Kyoshin | Bleed and Life Steal on Hit |
| `H029_FEAT00127_Active_CCAllSurroundingEnemies` | Kyoshin | Crowd Control All Surrounding Enemies |
| `H030_FEAT00128_BulletDefenseDebuff` | Pirate | Bullet Defense Debuff |
| `H030_FEAT00129_BulletRicochetBleed` | Pirate | Bullet Ricochet Bleed |
| `H030_FEAT00130_ExplosiveGrenade` | Pirate | Explosive Grenade |
| `H030_FEAT00131_AoEKnockBack` | Pirate | Area Knock Back |
| `H031_FEAT00132_Alt_Passive_DualMode_Self_Buffs` | Medjay | Dual Mode Self Buffs (passive) |
| `H031_FEAT00133_Alt_Passive_DualMode_Target_Debuffs` | Medjay | Dual Mode Target Debuffs (passive) |
| `H031_FEAT00134_Alt_Active_DualMode_HealAll_HealSelf` | Medjay | Dual Mode Heal All Heal Self |
| `H031_FEAT00135_Alt_Active_DualMode_DMGAOE_DMGProjectile` | Medjay | Dual Mode Damage Area Damage Projectile |
| `H032_FEAT00137_FightMove_FrontThrow` | Afeera | Front Throw |
| `H032_FEAT00138_Passive_DefenseBuffAfterAnyHit` | Afeera | Defense Buff after Any Hit (passive) |
| `H032_FEAT00139_FightMove_BackThrow` | Afeera | Back Throw |
| `H032_FEAT00140_ProjectileBounceDefenseDebuff` | Afeera | Projectile Bounce Defense Debuff |
| `H033_FEAT00142_Passive_GhostForm` | Ocelotl | Ghost Form (passive) |
| `H033_FEAT00143_RevengeMark` | Ocelotl | Revenge Mark |
| `H033_FEAT00144_Passive_Buff_on Kill` | Ocelotl | Buff on Kill (passive) |
| `H033_FEAT00145_Active_Grapple` | Ocelotl | Grapple |
| `H034_FEAT00146_Passive_HealingAoEOnSuperiorBlock` | Varangian Guard | Healing Area on Superior Block (passive) |
| `H034_FEAT00149_DamageDebuffAoE` | Varangian Guard | Damage Debuff Area |
| `H034_FEAT00150_DefBuffOnSuperiorBlock` | Varangian Guard | Defense Buff on Superior Block |
| `H034_FEAT00151_AttackAoEOnEmbedded` | Varangian Guard | Attack Area on Embedded |
| `H035_FEAT00152_Active_TargetDefenseDebuff` | Sohei | Target Defense Debuff |
| `H035_FEAT00153_Active_ConsumeGlowsForHealth` | Sohei | Consume Glows for Health |
| `H035_FEAT00154_Passive_AttackBuffOnMaxGlows` | Sohei | Attack Buff on Max Glows (passive) |
| `H035_FEAT00155_Active_GainAllGlows` | Sohei | Gain All Glows |
| `H036_FEAT00160_Passive_Brutal_IconicMoveBuff` | Khatun | Brutal Iconic Move Buff (passive) |
| `H036_FEAT00161_Passive_Relentless_SoftFeintsImproved` | Khatun | Relentless Soft Feints Improved (passive) |
| `H036_FEAT00162_Passive_Intimidation_OnKillDebuff` | Khatun | Intimidation on Kill Debuff (passive) |
| `H036_FEAT00163_Active_BloodyWrath_Attack` | Khatun | Bloody Wrath Attack |
| `H037_FEAT00168_Active_QuickPoseChange` | Virtuosa | Quick Pose Change |
| `H037_FEAT00169_Passive_PoseSwitchBuff` | Virtuosa | Pose Switch Buff (passive) |
| `H037_FEAT00170_Passive_MarkedDebuff` | Virtuosa | Marked Debuff (passive) |
| `H037_FEAT00171_Active_GlobalHeal` | Virtuosa | Global Heal |
| `H038_FEAT00185_Passive_Selfish_CanKillOwnMinions` | Juren | Selfish Can Kill Own Minions (passive) |
| `H038_FEAT00186_Active_Treason_SellTeammates` | Juren | Treason Sell Teammates |
| `H038_FEAT00187_Passive_Superiority_ATKBuff` | Juren | Superiority Attack Buff (passive) |
| `H038_FEAT00188_Active_Opportunistic_MoreDamageTaken` | Juren | Opportunistic More Damage Taken |
| `H039_FEAT00189_Passive_SwapTargetBuff` | Arakure | Swap Target Buff (passive) |
| `H039_FEAT00190_Active_AOEAttDebuff` | Arakure | Area Attack Debuff |
| `H039_FEAT00191_Active_SelfHeal` | Arakure | Self Heal |
| `H039_FEAT00192_Active_Gangfight` | Arakure | Gang Fight |
| `KAF_FEAT00164_CrossbowTG` |  | Crossbow |
| `KAF_FEAT00165_Passive_BleedHitDefenseBuff` |  | Bleed Hit Defense Buff (passive) |
| `KAF_FEAT00173_Active_Fearitself` |  | Fear Itself |
| `KAF_FEAT00182_Active_PKSharpenBladeReworked` |  | Peacekeeper Sharpen Blade Reworked |
| `UnSaHy301_Heal` |  | Heal |

### Events and guardians

| Feat | Kind | In words |
|---|---|---|
| `Expansion_TSGM_Guardian_FireStorm` |  | Guardian Fire Storm |
| `Expansion_TSGM_Guardian_Grenade` |  | Guardian Grenade |
| `Expansion_TSGM_Guardian_SmokeBomb` |  | Guardian Smoke Bomb |
| `FEATEVENT00001_S13TU2_Rewind` |  | Rewind |
| `FEATEVENT00002_S13TU2_Teleport` |  | Teleport |
| `FEATEVENT00003_S13TU2_AoEFreeze` |  | Area Freeze |
| `FEATEVENT00004_S13TU2_AoEDamage` |  | Area Damage |
| `FEATEVENT00007_GMES16TU1_Passive_SuperArmorDamageReduction` | passive | Super Armor Damage Reduction |
| `FEATEVENT00008_GMES16TU1_Active_MultipleCCAoE` |  | Multiple Crowd Control Area |
| `FEATEVENT00009_GMES19TU2_DbDBearTrap` |  | DbD Bear Trap |
| `FEATEVENT00010_GMES19TU2_DbDTeleport` |  | DbD Teleport |
| `FEATEVENT00011_AOE_BurnZones` |  | Area Burn Zones |
| `FEATEVENT00012_AOE_BodySlam` |  | Area Body Slam |
| `FEATEVENT00013_TeleportSlam` |  | Teleport Slam |

### Story feats

| Feat | Kind | In words |
|---|---|---|
| `Campaign_AI_Grenade` |  | AI Grenade |
| `Campaign_AI_Unbalance` |  | AI Unbalance |
| `Campaign_Boss_Apollyon_FireBlades` |  | Boss Apollyon Fire Blades |
| `Campaign_Boss_Apollyon_FireBreath` |  | Boss Apollyon Fire Breath |
| `Campaign_Boss_Iori_ArrowStorm` |  | Boss Iori Arrow Storm |
| `Campaign_Boss_Iori_Smokebomb` |  | Boss Iori Smoke Bomb |
| `Campaign_Feat_Active_Bleed_Lvl1` |  | Bleed Level 1 |
| `Campaign_Feat_Active_Bleed_Lvl2` |  | Bleed Level 2 |
| `Campaign_Feat_Active_Bleed_Lvl3` |  | Bleed Level 3 |
| `Campaign_Feat_Active_BuffOnParry_Lvl1` |  | Buff on Parry Level 1 |
| `Campaign_Feat_Active_BuffOnParry_Lvl2` |  | Buff on Parry Level 2 |
| `Campaign_Feat_Active_DamageBuff_Lvl1` |  | Damage Buff Level 1 |
| `Campaign_Feat_Active_DamageBuff_Lvl2` |  | Damage Buff Level 2 |
| `Campaign_Feat_Active_DamageBuff_Lvl3` |  | Damage Buff Level 3 |
| `Campaign_Feat_Active_Fast_Stamina_Regen_Lvl1` |  | Fast Stamina Regen Level 1 |
| `Campaign_Feat_Active_Fast_Stamina_Regen_Lvl2` |  | Fast Stamina Regen Level 2 |
| `Campaign_Feat_Active_Focus_Lvl1` |  | Focus Level 1 |
| `Campaign_Feat_Active_Focus_Lvl2` |  | Focus Level 2 |
| `Campaign_Feat_Active_Focus_Lvl3` |  | Focus Level 3 |
| `Campaign_Feat_Active_Shield_Lvl1` |  | Shield Level 1 |
| `Campaign_Feat_Active_Shield_Lvl2` |  | Shield Level 2 |
| `Campaign_Feat_Active_Shield_Lvl3` |  | Shield Level 3 |
| `Campaign_Feat_Active_Unblockable_Lvl1` |  | Unblockable Level 1 |
| `Campaign_Feat_Active_Unblockable_Lvl2` |  | Unblockable Level 2 |
| `Campaign_Feat_Bleed_Miniboss` |  | Bleed Miniboss |
| `Campaign_Feat_Bot_Catapult` |  | Bot Catapult |
| `Campaign_Feat_Passive_BuffonExecute_Lvl1` | passive | Buff on Execute Level 1 |
| `Campaign_Feat_Passive_BuffonExecute_Lvl2` | passive | Buff on Execute Level 2 |
| `Campaign_Feat_Passive_BuffonExecute_Lvl3` | passive | Buff on Execute Level 3 |
| `Campaign_Feat_Passive_BuffonKill_Lvl1` | passive | Buff on Kill Level 1 |
| `Campaign_Feat_Passive_BuffonKill_Lvl2` | passive | Buff on Kill Level 2 |
| `Campaign_Feat_Passive_BuffonKill_Lvl3` | passive | Buff on Kill Level 3 |
| `Campaign_Feat_Passive_DamageBuff_Lvl1` | passive | Damage Buff Level 1 |
| `Campaign_Feat_Passive_DamageBuff_Lvl2` | passive | Damage Buff Level 2 |
| `Campaign_Feat_Passive_DamageBuff_Lvl3` | passive | Damage Buff Level 3 |
| `Campaign_Feat_Passive_DamageReduction_Lvl1` | passive | Damage Reduction Level 1 |
| `Campaign_Feat_Passive_DamageReduction_Lvl2` | passive | Damage Reduction Level 2 |
| `Campaign_Feat_Passive_HPBoost_Lvl1` | passive | Health Boost Level 1 |
| `Campaign_Feat_Passive_HPBoost_Lvl2` | passive | Health Boost Level 2 |
| `Campaign_Feat_Passive_Regen_Lvl1` | passive | Regen Level 1 |
| `Campaign_Feat_Passive_Regen_Lvl2` | passive | Regen Level 2 |
| `Campaign_Feat_Pickup_AssassinsAura` |  | Assassin's Aura |
| `Campaign_Feat_Pickup_AutoTechThrows` |  | Auto Tech Throws |
| `Campaign_Feat_Pickup_BlockGrabs` |  | Block Grabs |
| `Campaign_Feat_Pickup_BuffAOE` |  | Buff Area |
| `Campaign_Feat_Pickup_Catapult` |  | Catapult |
| `Campaign_Feat_Pickup_Champions _Banner` |  | Champion's Banner |
| `Campaign_Feat_Pickup_CurseStamina` |  | Curse Stamina |
| `Campaign_Feat_Pickup_Harder` |  | Harder |
| `Campaign_Feat_Pickup_RevengeMeterAttacks` |  | Revenge Meter Attacks |
| `Campaign_Feat_Pickup_SitDown` |  | Sit Down |
| `Campaign_Feat_Pickup_Stampede` |  | Stampede |
| `Campaign_FeatPickup_ArrowStorm` |  | Arrow Storm |
| `Campaign_FeatPickup_CantBleed` |  | Can't Bleed |
| `Campaign_FeatPickup_CurseAOE` |  | Curse Area |
| `Campaign_FeatPickup_Exotic_Firebow` |  | Exotic Fire Bow |
| `Campaign_FeatPickup_Exotic_FireStorm` |  | Exotic Fire Storm |
| `Campaign_FeatPickup_Exotic_PoisonTrap` |  | Exotic Poison Trap |
| `Campaign_FeatPickup_FireStorm` |  | Fire Storm |
| `Campaign_FeatPickup_Fuse` |  | Fuse |
| `Campaign_FeatPickup_HuntersMark` |  | Hunter's Mark |
| `Campaign_FeatPickup_JavelinThrow` |  | Javelin Throw |
| `Campaign_FeatPickup_Kiai` |  | Kiai |
| `Campaign_FeatPickup_Kunai` |  | Kunai |
| `Campaign_FeatPickup_Motivate` |  | Motivate |
| `Campaign_FeatPickup_Rage` |  | Rage |
| `Campaign_PROTO_Ballista` |  | Ballista |
| `GeVk401_FireStorm_Ragnar_Left` |  | Fire Storm Ragnar Left |
| `GeVk401_FireStorm_Ragnar_Right` |  | Fire Storm Ragnar Right |

### Old ones, not used by the game any more

| Feat | Kind | In words |
|---|---|---|
| `DEP-Campaign_FeatPickup_Catapult` |  | Catapult |
| `DEP-Campaign_FeatPickup_Champions Banner` |  | Champion's Banner |
| `DEP_Campaign_FeatPickup_ArrowStrike` |  | Arrow Strike |
| `DEP_Campaign_FeatPickup_Berzerker` |  | Berserker |
| `DEP_Campaign_FeatPickup_Bleed` |  | Bleed |
| `DEP_Campaign_FeatPickup_BleedTrap` |  | Bleed Trap |
| `DEP_Campaign_FeatPickup_Crossbow` |  | Crossbow |
| `DEP_Campaign_FeatPickup_CurseFlag` |  | Curse Flag |
| `DEP_Campaign_FeatPickup_DamageBuff` |  | Damage Buff |
| `DEP_Campaign_FeatPickup_FireTrap` |  | Fire Trap |
| `DEP_Campaign_FeatPickup_Focus` |  | Focus |
| `DEP_Campaign_FeatPickup_Longbow` |  | Long Bow |
| `DEP_Campaign_FeatPickup_MaxLifeBoost` |  | Max Life Boost |
| `DEP_Campaign_FeatPickup_MinionSlayer` |  | Minion Slayer |
| `DEP_Campaign_FeatPickup_SpecialGrenades` |  | Special Grenades |
| `DEP_Campaign_FeatPickup_SuperSoaker` |  | Super Soaker |
| `DEP_Campaign_FeatPickup_ThrowingAxe` |  | Throwing Axe |
| `DEP_Campaign_FeatPickup_Unblockable` |  | Unblockable |
| `DEP_UnKtTk101_CaptainCrusher` |  | Captain Crusher |
| `DEPRECATED-Campaign_Feat_Passive_XPBoost_Lvl1` | passive | XP Boost Level 1 |
| `GeTk101_Aggro_CUT_USE_REVIVEFASTER_INSTEAD` |  | Aggro |

## Commands by file

Commands can also be written into `fh_cmd.txt` in the game folder, one per line: the game runs them as if they were typed, and the answers are in `fh_console.log`. The tests in `tests/live` work this way. Every `fh_` command works, and these, which only exist there:

| Command | What it does |
|---|---|
| `!ping` | is the DLL there |
| `!cmds [text]` | the game's own console commands |
| `!flow` | the menu's state machines |
| `!msg <address>` | posts a menu message |
| `!menu [name]` | the menu asked for |
| `!charsel` | takes the last hero in the hero choice, once |
| `!divs`, `!divnames` | maps and modes of the custom match list |
| `!enc <id>`, `!encdump`, `!encmap` | arcade quests and their chapters |
| `!loctext <first> <last>` | the game's texts |
| `!objtext <vtable>` | objects of a class with their texts |
| `!defaultlooks` | the heroes' normal gear |
| `!bz`, `!bzread <file>`, `!inv` | store data and inventory |
| `!chatsys`, `!chatset`, `!chatwatch`, `!chattest`, `!chatmode`, `!chatline` | the chat window |
| `!di`, `!kb`, `!pad`, `!kq`, `!src` | keyboard, mouse and controller state |
| `!ilock`, `!iunlock <n>`, `!layers`, `!layeron <n>` | what blocks input |
| `!read <address> <length>`, `!q <address> [count]`, `!refs <address> [count]`, `!scan <address>`, `!findobj <vtable>`, `!findtext <word>` | looks into the game's memory |
| `!hwbp <address>`, `!vtrace <vtable>` | who uses an address, who calls a class |
| `!write <address> <bytes>`, `!patch <address> <bytes>`, `!call <address> [arguments]` | changes the game's memory or runs its code: a mistake crashes it |

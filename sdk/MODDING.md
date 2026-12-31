# Making mods for For Honor: Unchained

**New here? Start with the [modding guide](https://junaidirf.github.io/unchained-docs/modding.html)**: short pages, screenshots and examples to copy. This file is the full reference.

A mod is a Windows x64 DLL in the `mods` folder (next to `OfflineTool.exe`, in the `FHUnchained` folder of the game). Unchained loads it when the game starts and gives it the API in `fhu_api.h`. You write C (or C++ with `extern "C"`); nothing else is needed.

**The quickest start:** copy the folder `template` (next to this file) and give the copy your mod's name, for example `sdk\mymod`. Double-click its `build.bat`: it compiles the mod and puts it into the `mods` folder. Start the game and type `fh_hello`. You need a C compiler: GCC from [MSYS2](https://www.msys2.org) or Visual Studio with C++.

The examples, each with the same `build.bat`:

| Folder in `examples` | Shows |
|---|---|
| `randmodcards` | the smallest one with a screen: a command opens 5 random modifier cards, the pick is given to you |
| `commanddemo` | running console commands, a small HUD |
| `fightdemo` | kills, feats, scores, reading a hero, healing, a kill feed |
| `emotewheel` | emotes, a key of its own, a menu during the fight, saving settings |
| `optionsdemo` | a page like the game's Options pages |
| `imagedemo` | your own pictures |
| `movewatch`, `movetweak` | which move a hero does; changing moves, two game modes |
| `cardduel` | a whole game mode: rounds, holding the round, a screen, LAN messages |
| `mapedit` | a map editor: the camera flies free, the mouse points at a place of the map, objects of the game are put there, copied, removed, saved |
| `survival` | a game mode in one round: waves of enemies, challenges for points, objectives on the HUD, a shop with the story's feats, the map's boosts beside you, for up to four players on LAN |
| `prophunt` | one seeker, everybody else hides as an object of the map: disguises, outlines, the heroes' voices, blocked keys, a shared state for LAN (version 11) |
| `lastman` | everyone against everyone with any number of fighters, the last one standing wins the round; own numbers in the game's bar at the top |

## Where to find what

| I want to ... | Section | Functions |
|---|---|---|
| start | [Quick start](#quick-start), [A game mode, step by step](#a-game-mode-step-by-step) | `add_command`, `on`, `log`, `print` |
| know when something happens | [Events](#events) | `on`, `after` |
| know who is there and how he is | [Match information](#match-information), [The fighters](#the-fighters-version-8) | `players`, `player_info`, `player_feat`, `player_move` |
| change a fighter | [The fighters](#the-fighters-version-8), [Modifiers](#modifiers), [Feats](#feats-version-9) | `add_health`, `teleport`, `jump`, `kill`, `respawn`, `max_health`, `give_modifier`, `give_feat` |
| allow or forbid something | [What the fighters may do](#what-the-fighters-may-do-version-9), [One fighter](#one-fighter-version-11), [Keys](#taking-keys-away-version-11) | `rule`, `fighter_rule`, `lock_feats`, `input_block` |
| hide somebody, silence him, turn him into an object, outline him | [One fighter](#one-fighter-version-11) | `hide_fighter`, `mute_fighter`, `disguise`, `outline` |
| let a hero speak, or do an emote | [Voices](#voices-version-11), [Emotes](#emotes-version-8) | `voice_lines`, `voice_cries`, `voice_play`, `play_emote_id` |
| decide how a round goes | [Keeping a round going](#keeping-a-round-going-version-9), [Everyone against everyone](#everyone-against-everyone-version-9), [Holding the round](#holding-the-round) | `keep_round`, `end_round`, `free_for_all`, `hold_round` |
| bring in more enemies | [Bots](#bots-during-a-match-version-9) | `bot_add`, `bot_add_as`, `soldier_add` |
| build something on the map | [Objects](#objects-in-the-match-version-9), [The map's own objects](#the-maps-own-objects-version-11), [Boosts](#the-maps-boosts-version-9) | `prop_add`, `map_object`, `trace`, `boost_move` |
| change moves | [Moves](#moves-version-2) | `move_set`, `move_link`, `move_replace` |
| draw something | [Screens](#screens-the-ui-kit), [A HUD on the game](#a-hud-on-the-game-version-7), [The game's own HUD](#the-games-own-hud-version-10) | `add_screen`, `add_hud`, `hud_text`, `image_load` |
| make it work on LAN | [The rules that matter](#the-rules-that-matter), [LAN](#lan-messages) | `share`, `lan_send`, `is_host` |
| keep something | [Keeping something](#keeping-something-between-sessions-version-9) | `save_set`, `save_get` |

Every function with its exact parameters is in `fhu_api.h`; [the list at the end](#all-functions) says in one line what each is for and who may call it.

## Quick start

```c
#include "fhu_api.h"

static const fhu_api *A;

static void hello(const char *args, void *user) {
    A->print("Hello from my mod");
}

static void round_end(const fhu_event *e, void *user) {
    A->log("round %d won by team %d", e->b, e->a);
}

__declspec(dllexport) int fhu_mod_init(const fhu_api *api) {
    if (api->version < 1) return 1;          /* too old: don't load */
    A = api;
    A->add_command("fh_hello", "Says hello", NULL, hello, NULL);
    A->on(FHU_EV_ROUND_END, round_end, NULL);
    return 0;                                /* 0 = loaded */
}
```

Build it (MSYS2 GCC; MSVC `cl /LD` works too):

```
gcc -shared -O2 -static-libgcc -o mymod.dll mymod.c
```

Put it in a folder of its own, with the same name as the DLL, and start the game:

```
FHUnchained\mods\mymod\mymod.dll
FHUnchained\mods\mymod\logo.png        your pictures and other files
```

`fh_console.log` says `mods api: loaded mymod\mymod.dll`, and lines from `A->log` start with `mod:`. A mod without extra files can also be just `FHUnchained\mods\mymod.dll`. If both exist, the one in the folder is used.

Updating while the game runs: a loaded DLL can't be overwritten. Copy the new one as `mymod.dll.new`; Unchained swaps it in at the next start.

## A game mode, step by step

A small mode, complete: every 15 seconds one fighter is "it" and glows for everybody, whoever is it when the time is over falls. It shows how all modes in `examples` are built:

1. **The host runs the rules**, in `FHU_EV_FRAME`. He keeps what everybody has to know in one struct.
2. **`share` gives that struct to every PC.** There is nothing to send, and nothing to receive.
3. **Every PC shows it**: the HUD, the bar at the top, outlines. Here the host is a PC like all others.

```c
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "fhu_api.h"

static const fhu_api *A;
static struct { int32_t on, seconds, left; char it[48]; } S;       /* the same on every PC; no pointers in it */
static ULONGLONG g_until;

static void next_one(void) {                                /* host: somebody who is alive */
    fhu_player p[64], up[64];
    int n = A->players(p, 64), k = 0;
    for (int i = 0; i < n && i < 64; i++) {
        fhu_player_info o = { sizeof(o) };
        if (A->player_info(p[i].name, &o) && o.alive) up[k++] = p[i];
    }
    S.left = k;
    if (k == 1) { S.on = 0; A->end_round(up[0].team); }     /* the last one: his team has won */
    if (k < 2) return;
    snprintf(S.it, sizeof(S.it), "%s", up[GetTickCount64() % k].name);
    g_until = GetTickCount64() + 15000;
    S.on = 1;
}
static void frame(const fhu_event *e, void *u) {
    if (A->is_host() && S.on && A->in_match()) {            /* 1: the rules */
        ULONGLONG now = GetTickCount64();
        S.seconds = g_until > now ? (int)((g_until - now + 999) / 1000) : 0;
        if (!S.seconds) { A->kill(S.it); S.on = 0; A->after(2000, (fhu_after_fn)next_one, NULL); }
    }
    if (S.on) A->outline(S.it, 0, 0xFF3020FF, 500);         /* 3: every PC draws it by itself */
}
static void round_start(const fhu_event *e, void *u) {
    memset(&S, 0, sizeof(S));
    if (!A->is_host() || strcmp(A->gamemode(), "hotpotato")) return;
    A->free_for_all(1);                                     /* everybody for himself */
    A->keep_round(-1);                                      /* only end_round ends the round */
    A->after(8000, (fhu_after_fn)next_one, NULL);
}
static void hud(const fhu_ui *ui, void *u) {                /* the render thread: it only reads S */
    char t[80];
    if (!S.on || !A->in_match()) return;
    snprintf(t, sizeof(t), "%s is it: %d s, %d left", S.it, (int)S.seconds, (int)S.left);
    ui->text(FHU_OBJ_X, FHU_OBJ_Y, FHU_FONT_LIST, t, 1, 0);
}
__declspec(dllexport) int fhu_mod_init(const fhu_api *api) {
    A = api;
    if (api->version < 11) return 1;
    api->add_gamemode("hotpotato", "Whoever is it when the time is over falls");
    api->share("hotpotato", &S, sizeof(S));                 /* 2: that is all the LAN code there is */
    api->on(FHU_EV_FRAME, frame, NULL);
    api->on(FHU_EV_ROUND_START, round_start, NULL);
    api->add_hud("hotpotato", hud, NULL);
    return 0;
}
```

Play it: `fh_gamemode hotpotato`, then an Elimination match with bots. From here on:

- What a player on another PC wants goes to the host with `lan_send` ([LAN](#lan-messages)), and the host does it. `examples/prophunt` has the shortest version of that.
- A mode has to clean up when it is switched off during a match: `FHU_EV_GAMEMODE`. At a new match the game's own rules are back by themselves.
- Look at `examples/lastman` next, then at `prophunt` and `survival`.

## When a mod fails

A bad pointer or a division by zero in your mod doesn't end the game: the call is stopped, the mod is switched off until the next start, and the console says where it happened. `fh_console.log` has the place in the DLL:

```
! mods api: mymod failed: bad memory access at mymod.dll+1a2b in its FHU_EV_KILL handler. It is switched off until the next start
```

With GCC, `addr2line -f -e mymod.dll 0x<image base + 1a2b>` names the line if you built with `-g` (the image base is in `objdump -p mymod.dll`).

A failure in the game's own code because of something a mod asked for, or in a thread the mod made, can't be undone: the game may end. The log then names the mod that was running. `__try` / `__except` around your own code isn't reached for the errors above. Memory the mod had allocated and locks it held at that moment stay as they were.

`fh_modlist` lists the loaded mods and the ones that failed.

## The rules that matter

**Threads.** Event and command callbacks all run on the game's main thread, one at a time, so they can share data freely. Screen draw functions run on the render thread: use only the `ui` functions and your own data there, and hand results to the main thread through a variable (see how both examples use `g_chosen`).

**Copy what you need.** Strings and data in an event are only valid during the callback.

**LAN.** Every PC in a match needs the same mods, and the same build of them: the PCs compare their lists, and when something differs, both players read it for 15 seconds at the start of the fight ("LAN: not the same mods on both PCs: ..."), also in the console. Anything that changes the fight is decided by the host:

- `give_modifier` and `hold_round` work only on the host. On another PC they return 0.
- A PC that joined asks the host's copy of your mod with `lan_send`, and the host acts. Card duel does this with its card pick.
- The host's modifier changes reach every PC and happen there at the same moment of the fight, so the PCs stay in sync.
- Exception: if the host turned on `fh_selfmods`, `give_modifier` with your own player name as the target works on any PC during a match. It is sent to the host as a request.

**Commands** must start with `fh_`. They show in the console's autocomplete with your help text and argument hint.

## Events

Register with `A->on(type, fn, user)`. The event's fields:

| Event | When | Fields |
|---|---|---|
| `FHU_EV_FRAME` | every frame | |
| `FHU_EV_MATCH_START` | a match is loading | |
| `FHU_EV_ROUND_START` | a round begins (from the match's warmup: modes without one, e.g. Hero Tactics, have none; use `FHU_EV_PLAYER_JOIN` too) | `a` round number |
| `FHU_EV_ROUND_END` | a round was won; the winner is standing | `a` winning team (0 = draw), `b` round number, `c` 1 if this ended the match |
| `FHU_EV_ROUND_OVER` | the round-end scene is over | `a` round number |
| `FHU_EV_SPAWN` | a hero spawned | `a` team, `b` 1 player / 2 bot, `s` name |
| `FHU_EV_DEATH` | a hero died | same as spawn |
| `FHU_EV_PLAYER_JOIN` | a name spawned for the first time this match | same as spawn |
| `FHU_EV_FLOW` | the game posted a flow message (menus, sessions) | `s` its name, `a` 1 if it was taken |
| `FHU_EV_LAN` | another PC's mod sent on a channel | `s` channel, `data`/`len` bytes, `a` 1 if from the host |
| `FHU_EV_GAMEMODE` | the game mode changed | `s` the name, "" = normal |
| `FHU_EV_KILL` (version 8) | a hero was killed | `s` the killer's name, `a` his team, `b` his kind (1 player, 2 bot, 3 a soldier or captain, 0 nobody: a fall, fire), `c` the victim's kind, `data` an `fhu_pair` (`who` = killer, `other` = victim) |
| `FHU_EV_SOLDIER_DEATH` (version 8) | a soldier or captain was killed | the same |
| `FHU_EV_FEAT` (version 8) | a hero used a feat | `a` team, `b` kind, `c` slot 1-4, `s` name, `data` an `fhu_feat` (id, name, cooldown, and whom it was used on) |
| `FHU_EV_SCORE` (version 8) | the game scored something for a hero: an assist, an execution, a captured point, damage | `a` team, `b` kind, `c` one of `FHU_SCORE_*`, `s` name, `data` an `fhu_pair` |
| `FHU_EV_RESPAWN` (version 8) | a hero came back during the round | same as spawn |
| `FHU_EV_HIT` (version 9) | an attack, feat or projectile reached a fighter | `s` the attacker's name, `a` his team, `b` his kind, `c` what came of it (`FHU_HIT_HIT`, `_BLOCK`, `_PARRY`, `_DEFLECT`, `_DODGE` ...), `data` an `fhu_hit` (both fighters, the damage, the attacker's move) |
| `FHU_EV_AREA` (version 11) | an area of effect begins: a bomb goes off, a banner stands, the stone of a catapult lands | `s` whose it is ("" = nobody's), `a` his team, `b` his kind, `data` an `fhu_area` (place, radius, the seconds until it hurts, the game's id of that kind of area) |
| `FHU_EV_SHARE` (version 11) | a PC that joined: the host's shared struct has changed | `s` its name |
| `FHU_EV_PLAYER_LEAVE` (version 12) | a player of another PC left the match, or a bot was taken out; `players` doesn't have him any more | `a` team, `b` 1 player / 2 bot, `s` name |
| `FHU_EV_MOVE` (version 3) | a hero started a move | `a` team, `b` 1 player / 2 bot, `s` name, `data` the move id (8 bytes, `uint64_t`) |

`sim_ms` is the fight's own clock when it happened (0 outside a match).

`after(ms, fn, user)` (version 11) calls `fn(user)` once, that much later, on the main thread. That saves the usual "is it time yet" in `FHU_EV_FRAME`. It also comes when the match has ended meanwhile, so check what you need there.

## Holding the round

At `FHU_EV_ROUND_END` the host can call `hold_round(1)`. The winner keeps standing in the round-end scene for as long as you need, and every PC holds too. `hold_round(0)` lets it go on; the next round follows about 1.5 s later, the game's own way. Card duel holds while the loser picks a card.

## Modifiers

- `modifier_count`, `modifier_get(i)`, `modifier_find(id)`: the arcade modifiers. You get their id, title, category (`Offensive`, `Defensive`, `Buff`, `Special`, `Drawback`) and description.
- `give_modifier(target, id, level, msg, len)`:
  - level 0 takes a modifier away again during a match (version 9): the same target and id as when you gave it.
  - target: a player's name, `team1`-`team4`, `all`, `players` or `bots`.
  - level: 1-3.
  - During a match it applies 1 second later on every PC, for this match only. Giving the same modifier again replaces its level.
  - Outside a match it goes into the list for the next match, like `fh_mods add`.
  - `msg` says what happened, or why not.
- A fighter has 60 places for modifiers (the game's feats and boosts use them too), so nearly all of them can be on at the same time.

## Match information

- `is_host`, `in_match`. In a match without other PCs the game's menu (Esc) pauses the fight: 1.5 seconds later `in_match` says 0, although the match goes on afterwards. A clock of your own has to stand still then
  (`examples/lastman` adds the time to its end), and what you have switched on for the player stays as it is until the match is left (`FHU_EV_FLOW` `ExitSession`, `QuitToMainMenu`).
- `local_name`, `local_team`. The team is known after the first spawn; 0 until then.
- `players(out, max)`: everyone seen this match, with name, team, bot and local flags.
- `round_number`, `round_wins(team)`.
- `rounds_to_win`: from the match's ROUNDS TO WIN option; Best of 9 gives 5.

## The fighters (version 8)

`player_info(name, &info)` reads a hero now: where he stands (`x`, `y`, `z` in metres, `z` is up), where he faces (`heading` 0-360, `rot` as a quaternion), health and stamina with their maximums, whether he is alive, and his kills, deaths, soldier kills and kill streak in this match. Set `info.size = sizeof(info)` first. It works from any thread, so also inside a HUD. `player_feat(name, 1-4, &feat)` gives the feat in that slot.

`add_health(target, amount)` and `add_stamina(target, amount)` change them about 1 second later, at the same moment on every PC, so LAN matches stay in sync. The targets are the same as for `give_modifier`. Only the host can do it; a PC that joined asks the host's copy of the mod with `lan_send`. Health stops at the hero's maximum, a negative amount never kills (1 is left), and the dead are not brought back.

```c
static void on_kill(const fhu_event *e, void *user) {      /* heal whoever kills a hero */
    const fhu_pair *p = e->data;
    if (A->is_host() && p->who_kind) A->add_health(p->who, 25);
}
```

The game's own match events, for any hero, bots too (host only, main thread). The game sends them to every PC and does them at the same moment:

- `teleport(name, x, y, z)`: puts him there, facing as before. Places are the same numbers `player_info` gives. Check that there is ground: the game doesn't.
- `kill(name)`: he dies, nobody gets the kill.
- `set_health(name, percent)`, `set_stamina(name, percent)`: 0 to 100 of his maximum. `set_health` returns 0 for a fallen hero. If he could die at the same moment, use `add_health`: it checks that in the moment itself.
- `set_timer(seconds)`: the match or round timer.

`fh_teleport <who> to <whom>` and `fh_teleport <who> <x> <y> <z>` try it in the console; `fh_fighters` shows names and places.

The example mod `examples/fightdemo` has a kill feed with your own values under it (`fh_killfeed 1`) and healing for kills (`fh_healonkill 25`). `fh_fighters` prints every hero's values in the console.

## Bots during a match (version 9)

`bot_add(team)` brings one more bot into that team while the match is running, `bot_remove(team)` sends the newest bot that `bot_add` put there away
again. Host only, main thread, 1 = asked for. The bot loads and comes in like the game's own: about 5 seconds later, or longer when many come at once.
`FHU_EV_PLAYER_JOIN` tells you his name when he spawns. The game picks his hero and level the same way as for the mode's own bots.

```c
static void wave(int n) {                      /* n more enemies */
    for (int i = 0; i < n; i++) A->bot_add(2);
}
```

- A new bot is a whole hero to load: the game stands still for 0.1 to 0.25 seconds. Ask for them when it doesn't hurt (your shop is open, before the round), and bring fallen ones back with
  `respawn`, which costs nothing. `examples/survival` does both.
- The game has 48 places for bots (64 minus `fh_humans` with that command). Asking for more than are free brings only as many as fit; `fh_console.log`
  says so.
- `bot_change(name)` sends any bot away, the mode's own too, and a new one with a random hero comes into his place a few seconds later. `examples/survival` does it while the shop is open, so every wave has new enemies.
- `bot_remove` only takes bots `bot_add` brought, the newest first. The mode's own bots stay. A bot that is still loading leaves as soon as he is in.
- LAN: the host's session makes them, like the mode's own bots, and the other PCs load the character too: he comes about 5 seconds later.
- Tested in Hero Tactics (13 bots on both teams, removed again) and Elimination: they come in during the round, also when the match was
  made with bots off.

`fh_bots add <team> [n]` and `fh_bots remove <team> [n]` do the same in the console.

`bot_add_as(team, character)` (version 9) brings a certain character instead of a random bot: the arcade's bosses (Holden Cross, Mercy, Ragnar, Runa, Seijuro,
Stone and others, each in up to three ranks) and its guests (Ezio, Cesare, the three guardians, the Hare Master, the Dark Prince). They have their own look, name and
way to fight. `bot_kind(i, name, len)` goes through the names, so does `fh_bots kinds [text]`; a part of the name is enough:

```c
A->bot_add_as(2, "Arcade_Boss_HoldenCross_Knight_Hybrid_Rank3");
```

He is loaded first, so he comes a few seconds later than a `bot_add`. On a LAN he comes when every PC has loaded him: usually about 5 seconds, on a slow PC 10 or more. If one can't after 45 seconds, a plain bot comes
in his place, so don't wait for his name: count who is there (`players`, `FHU_EV_PLAYER_JOIN`). `bot_remove` sends him away like the others. The story's own bosses (Apollyon, Vikingator) can't come:
their data are only in the story's maps, and the game doesn't load them from there in a match. In the console: `fh_bots add <team> <character>`.

`soldier_add(team, kind, xyz)` (version 9) brings a soldier or officer into any mode: `sergeant`, `captain`, `captain_guard`, `archer` or `pikeman`, in the look of the
team's faction. They are not bots: no name, no portrait. They stand where you put them (`xyz`, NULL = a start place of the team) and fight whoever comes near. A new round brings the fallen ones back to life, like all fighters: call `soldiers_kill` then if you don't want them.
`soldiers(team)` says how many are alive, `soldier_list(team, xyz, max)` where they stand (on every PC), `soldiers_kill(team)` makes them fall, and `FHU_EV_SOLDIER_DEATH` tells you about each one. With
other PCs in the match he comes 12 seconds later, at the same moment on all of them (each PC has to load and make him first). In the console: `fh_bots soldier <team> <kind>` puts one in front of you.

`respawn(name)` brings a fallen hero (player or bot) back a second later, at one of his team's start places. Host only, main thread; 0 = he hasn't
fallen, there is nobody with that name, or you aren't the host. `fh_respawn <who>` does it in the console. `examples/survival` brings the mode's own enemies back for the next wave that way.

## Keeping a round going (version 9)

`keep_round(team)`: this team can't win the round any more, so the round goes on although its goal is met: in Elimination when every enemy is down, for
example, so that more can come. The other team can still win it, and a forfeit or a cheat ends it as always. `keep_round(0)` gives the game its own rule
back; every new match starts that way. Host only; the other PCs of a LAN match follow the host.

```c
A->keep_round(A->local_team());                /* only my own death ends the round now */
```

`keep_round(-1)`: no team can win it. `fh_keepround <team>` does the same in the console.

`end_round(team)` (version 11) is the other way round: the round is over now and that team has won it, whatever the mode's rule says, also while `keep_round` holds it. The winner scene, the score and the next
round follow as always. A mode that knows its winner needs nothing else: `keep_round(-1)` at the start, `end_round(team)` at the end.

## Everyone against everyone (version 9)

`free_for_all(1)`: teammates are enemies too, whatever the teams: they can be locked on, hit and killed, and bots attack them. A fighter himself stays
his own friend. Every new match starts with teams again. Host only; the other PCs follow. `fh_ffa 1` does it in the console. Who has fallen can watch everybody with Q and E, not only his team.

The mode still counts teams, so hold its rule back until one fighter is left:

```c
A->free_for_all(1);
A->keep_round(-1);                              /* when the round begins */
...
if (alive == 1) A->keep_round(0);               /* the game ends the round, his team has won it */
```

`start_places(xyz, max)` fills in the map's start places (x, y, z each) and returns how many there are: ground to stand on, for `teleport` and
`boost_move`. `examples/lastman` is a whole mode made of this: any number of fighters (`fh_teamsize`), spread over the map, and a time limit after which everybody bleeds.

The others of the player's team also look like enemies: orange marks, health bars and map dots, no outline, and they stand on the other side of the bar at the top. Every PC does
that for its own player.

## Objects in the match (version 9)

`prop_add(name, xyz, heading, size, solid)` puts an object of the game's files into the running match: crates, trees, rocks, statues, walls, bridges, whole buildings, about 14000
(`prop_name(i)`, or `fh_prop list [text]`). It returns the object's number for `prop_move` and `prop_remove`.

```c
float at[3] = { me.x + 4, me.y, me.z };
int crate = A->prop_add("GEN_PRO_N_CrateDamaged_01A", at, 90, 1.5f, 1);      /* one and a half times as big, solid */
at[2] += 0.5f;
A->prop_move(crate, at, 45, 1.5f);
```

- It has to be loaded first, a second or so (`ready` in `prop_get`). Some come out of the file of a whole map section: the picture can stand still for up to a second then, so better not
  during a fight. All objects are gone when the match ends.
- `solid` 1: nobody walks through it. An object that has a collider in the game keeps it, exactly, at any size. The others are only a picture in the game's files: they get a box as big as the object, so nobody gets into such a building; put it together from
  smaller pieces or use 0. Of a tree only the trunk is
  solid, grass, lights and smoke never are. Bots don't know about the objects: they look for their way as if nothing was there.
- `prop_move` can be called every frame, the solid part follows when the object has stood still for 0.3 seconds. In a LAN match the other PCs only hear of the place where it comes to rest.
- `prop_tilt(prop, pitch, roll)` (version 13) leans it, in degrees, on top of its heading: pitch 90 = it lies on its back, roll 90 = on its right side. The place of the object stays where it is, it turns around that.
  The solid part and the walls lean with it: a plank becomes a ramp. Ladders stay upright. `prop_tilted` says how it leans now.
- An object that somebody is still placing (version 12): `prop_add` with `solid | FHU_PROP_DRAFT`, or `prop_draft(prop, 1)` for one that is there. It is only seen on this PC and not solid until `prop_draft(prop, 0)`; then everybody gets it as it is. `examples/mapedit` holds the one in the hand like that.
- `props_save("name")` and `props_load("name")` keep a layout in `<mod folder>\maps\name.txt`, one object in a line. `fh_prop save / load name` do the same.
- Host only, main thread. In a LAN match the other PCs get every change; an object is solid from the moment on that all of them have it loaded. What stands on it, climbs it or is thrown into it is the same on every PC.

`examples/mapedit` (`fh_mapedit`) is a whole editor made with these.

`solid` says what the object does (version 10): `FHU_PROP_SEEN` 0 = only seen, `FHU_PROP_SOLID` 1, `FHU_PROP_SPIKES` 2 = solid, and who is thrown, pushed or knocked into it dies,
`FHU_PROP_FIRE` 3 = not solid, and it burns every hero who stands in it. Any object can be any of these; the game's own spike traps are the ones called `GP_INT_..Spike..`
(`fh_prop list GP_INT_`); he stays stuck in them, as on the game's maps;
other names with "Spike" are decoration, or only the stand for some. The game's own fires are
`GP_INT_FireDamageVolume_..`: who comes in stumbles and burns like in the maps' fires, also for a while after he is out.

```c
float at[3] = { me.x, me.y + 8, me.z };
A->prop_add("GP_INT_V_SpikeBarricade_2m_01A", at, 0, 1, FHU_PROP_SPIKES);
at[0] += 6;
A->prop_add("GP_INT_FireDamageVolume_LargeFire", at, 0, 1, FHU_PROP_FIRE);
```

Who is thrown or knocked back against a solid object hits it like a wall of the map and is stunned. Where an object is a wall is measured from its real shape: a closed door is one, a door frame or an
arch only at its posts (he flies through the middle), stairs only at their back and sides, low things not at all. `FHU_PROP_WALL` 4 makes any object solid and a wall on all four sides of its box,
also a bush or a doorway:

```c
float at[3] = { me.x, me.y + 8, me.z };
A->prop_add("GEN_VEG_N_BushMedium_01A", at, 0, 1, FHU_PROP_WALL);
```

`FHU_PROP_BREAKS` 5 (version 13) is solid until somebody has stood on it for 12 seconds, all in all: then it breaks and he falls, and ten seconds later it is there again. The ice of Ice Brawlers
(`GP_INT_C02_BreakableIce_Patch_01A` to `_11A`) cracks step by step as on its map; any other object trembles before it goes:

```c
float at[3] = { me.x, me.y + 8, me.z + 4 };
int ice = A->prop_add("GP_INT_C02_BreakableIce_Patch_02A", at, 0, 1, FHU_PROP_BREAKS);
int plank = A->prop_add("GEN_STR_K_Fence4m_01A", at, 0, 1, FHU_PROP_SOLID);
A->prop_tilt(plank, 0, 30);
```

`FHU_PROP_USE` 6 (version 14) is not finished and off until it is switched on: `props_usable(1)`, or `fh_prop usable 1` in the console, for this PC and for good. It makes the game's own things usable, with its buttons and moves: a ballista to aim and shoot with (`GP_INT_TSGM_Ballista_PVP`), a lever (`GP_INT_Lever`), a pit
cover (`GP_INT_PitCover`). An object that has nothing to use is just solid, and so are the traps that watch an area (geysers, explosive traps, paper walls): the game can take those only when a match starts. Not on
a LAN: there they are only solid. Known fault: their icons can hang in the air. While it is off they are just solid.

A lever moves the nearest trap within 40 m, or, when there is none, the nearest object with Gate, Door or Portcullis in its name. `prop_link(lever, target)` connects it with a certain one. A pit cover opens as on the maps. Anything
else is a gate: it goes up by its own height, one can walk through, and the next pull brings it down again. Each pull is an `FHU_EV_LEVER` (`a` the lever, `b` what it moves, `c` 1 = a gate opens):

```c
float at[3] = { me.x, me.y + 5, me.z }, there[3] = { me.x + 8, me.y + 5, me.z };
int lever = A->prop_add("GP_INT_Lever", at, 0, 1, FHU_PROP_USE);
int gate = A->prop_add("GEN_STR_K_Fence4m_01A", there, 90, 1, FHU_PROP_SOLID);
A->prop_link(lever, gate);
A->prop_add("GP_INT_TSGM_Ballista_PVP", (float[3]){ me.x - 5, me.y, me.z }, 0, 1, FHU_PROP_USE);
```

The ladders of the maps can be placed and climbed: `GP_INT_N_Ladder03m` to `GP_INT_N_Ladder12m` (`fh_prop list Ladder`). The hero climbs in the direction of `heading`, so put the ladder in front of
a wall with that wall ahead of it. The length is fixed, `size` is always 1. A ladder somebody is on goes away when he has left it.

`prop_bounds(prop, min, max)` (version 10) says how big an object looks: the smallest and the biggest x, y and z of its model from its place, in its own directions (heading 0), size
counted in. For a tilted object it is still the upright box, in the axes that lean with it. That is what you need to put something on top of it, or to draw a box around it (`ui->line`).

## The camera (version 10)

`camera_get(&c)` tells where the camera of this PC is, `camera_set(&c)` puts it anywhere: a place, a heading and a pitch in degrees, an angle of view (0 = as the game has it). It stays there
until you give the next one, `camera_set(NULL)` gives it back to the game, and at the next match it is the game's anyway. The hero stays where he is and nobody else sees a difference.

```c
static float angle;
static void orbit(const fhu_event *e, void *u) {             /* FHU_EV_FRAME: once around the hero, from 6 m away */
    fhu_player_info me = { sizeof(me) };
    if (!A->player_info(A->local_name(), &me)) return;
    angle += 0.5f;
    if (angle > 360) { A->camera_set(NULL); return; }
    float a = angle * 0.0174533f;
    fhu_camera c = { me.x - 6 * sinf(a), me.y - 6 * cosf(a), me.z + 2.5f, angle, -10, 0 };
    A->camera_set(&c);
}
```

It may be called from any thread. A camera that is steered with the mouse is best set in the screen's draw function: that runs once for each picture.

## What is there: a line through the map (version 10)

`trace(from, to, ignore, &t)` finds the first thing on the way from one place to another: the ground, a wall, a solid object. `t.x t.y t.z` is where, `t.nx t.ny t.nz` which way that
side looks (0 0 1 = the ground), `t.prop` the object's number or 0 for the map, `t.name` what the game calls it ("GEN_PRO_K_Crate_03A_012"; without
the number at the end it is a name for `prop_add`, if it is one of the list; also without a hit, for a part of the map that only is to be seen). `ignore` = an object it goes through. Fighters are not hit.

The fight answers in its next step. So the call returns the answer to your last question, about 50 ms old, and 1 when there is one: ask in every frame. How high the ground is under a place:

```c
static float ground(float x, float y, float z) {             /* called in every frame */
    static float at;
    float from[3] = { x, y, z + 2 }, to[3] = { x, y, z - 30 };
    fhu_trace t;
    if (A->trace(from, to, 0, &t) && t.hit) at = t.z;
    return at;
}
```

With `ui->ray(x, y, from, dir)`, the line from the camera through a place of the picture, it finds what the mouse points at (`examples/mapedit`).

## What the fighters may do (version 9)

`rule(name, on)` allows (1) or forbids (0) something for every fighter in this match, whatever the mode says; -1 = as the mode has it. The names are the game's
own: `Feats`, `Revive`, `Feint`, `Parry`, `Deflect`, `Dodge`, `Roll`, `GuardBreak`, `Throw`, `LightAttack`, `StrongAttack`, `ZoneAttack`, `Revenge`, `Sprint`, `Emote`, `LockTarget` and more, 50
in all (`fh_rule` lists them, `fh_rule Feint 0` tries one). Host only; the other PCs follow; every new match starts without rules.

```c
A->rule("Feats", 1);                            /* feats also in Duel, Brawl, Hero Tactics */
A->rule("Feint", 0);                            /* nobody can feint */
```

## One fighter (version 11)

`fighter_rule(name, rule, on)` is `rule` for one fighter only, and wins over it. Next to the names above these are useful here: `Movement` (0 = he stands where he is), and `LockedOn`, `SnappedOn`, `AimedAt` (0 = others can't lock on
to him, are not pulled towards him, can't aim at him), and `Lock`, `LockTarget`, `StanceChange` (all three 0 = no guard mode). A bot with `Movement` 0 just stands there.
`Hold` (version 12) is not one of the game's: 1 = he stays exactly where he is, also in the middle of a jump; -1 lets him go, and he falls.

`hide_fighter(name, 1)`: nobody sees him any more, his armour and weapon neither. He is still there: he can walk, be hit and make noise. `mute_fighter(name, 1)` takes the noise away too: steps, armour, weapon and voice; only what `voice_play` lets him say is heard. His name and health bar belong to the HUD (`hud_show(FHU_HUD_FIGHTERS, 0)`).

`disguise(name, object, size)`: he looks like an object of the game, any name that `prop_add` takes. While he walks it goes with him and turns as he turns; when he stands it stands perfectly still, without the small steps and the breathing of a fighter. For the fight he is the fighter he always was. NULL = himself again.

```c
A->disguise("[BOT]Kenji", "GEN_PRO_F_Barrel_01A", 1);
const char *no[] = { "LockedOn", "SnappedOn", "AimedAt", "LightAttack", "StrongAttack" };
for (int k = 0; k < 5; k++) A->fighter_rule("[BOT]Kenji", no[k], 0);
```

All of these: host only, every PC of the match does it, until the match ends. They stay when he falls and in the next round, so set them back yourself (-1, 0, NULL). An object is loaded first, a second or so; until then nobody sees him.

`max_health(name, amount)` gives him another greatest health, about a second later; he keeps his share of it (half full stays half full). It holds until he comes back or the next round begins, so give it again then.

`jump(name, speed)`: he jumps, 1.2 m high and a second long, over low things and down from edges. Walls and roofs stop him, and he stands on what he comes down on. `speed` is the way he goes while he is up, x and y in metres a second; NULL = straight up. The heroes have no
animation for it, so it is made for disguised fighters: `examples/prophunt` does it with the Space bar.

`outline(name, 0, 0xRRGGBBAA, ms)` draws the game's own outline around a fighter, or around his disguise, also through walls. `outline(NULL, prop, ...)` does it around an object of `prop_add`. Only on this PC: that way only the ones who
should see it do. Calling it again changes the colour and the time, 0 ms takes it off.

```c
static void on_area(const fhu_event *e, void *user) {        /* FHU_EV_AREA: my bomb shows who is near */
    const fhu_area *a = e->data;
    fhu_player p[64];
    int n = A->players(p, 64);
    if (strcmp(a->who, A->local_name())) return;
    for (int i = 0; i < n && i < 64; i++) {
        fhu_player_info o = { sizeof(o) };
        if (p[i].is_local || !A->player_info(p[i].name, &o)) continue;
        float dx = o.x - a->x, dy = o.y - a->y;
        if (dx * dx + dy * dy < 8 * 8) A->outline(p[i].name, 0, 0xFF7A1AFF, 6000);
    }
}
```

In the console: `fh_fighter rule | hide | mute | look | health | jump | line`.

## Taking keys away (version 11)

`input_block(FHU_INPUT_MOVE | FHU_INPUT_FIGHT)`: these keys do nothing for the player of this PC, on keyboard and controller, until `input_block(0)` or the end of the match. `FHU_INPUT_MOVE`, `_FIGHT`, `_FEATS`, `_EMOTES` can be added up,
`FHU_INPUT_ALL` is everything. The camera can always be turned. It is taken out before the game sends the keys to the other PCs, so it works at once and a LAN match stays in step. Each PC does it for itself.

With `fighter_rule` the fight forbids something: right for bots and for the rules of a mode. `input_block` is for what a player chooses for himself, like freezing in `examples/prophunt`.

## Voices (version 11)

`voice_lines(name, out, max)` lists what that hero can say: his taunts and cheers, the lines of his other emotes, the shouts at executions and feats, and sounds without words (breath, effort). `kind` says which it is, `words` is 1 for the ones
in which he says something, `name` is the game's own name of the sound. Every hero has at least 8 taunts, cheers and shouts with words, most have more than 20. The shouts at
executions (`FHU_VOICE_KILL`) are as long as the execution, up to 12 seconds, and often begin with silence; the others start at once. `voice_play(name, id)` lets him say one, and every PC hears it from where he stands.

```c
static fhu_voice v[400];
int n = A->voice_lines(A->local_name(), v, 400);
for (int k = 0; k < n && k < 400; k++) if (v[k].kind == FHU_VOICE_TAUNT && v[k].words) { A->voice_play(A->local_name(), v[k].id); break; }
```

`voice_cries(out, max)` (version 12) lists the lines of all heroes instead: what they shout in their own language at their special attacks ("Incredibilis!", "Miserum!"), 249 of them from 73 voices, 1 to 5 seconds long, every one with
words. `voice_play` lets any fighter say them, whoever he is; the hero's sounds are loaded for the line, so it can come a moment later, and leave the memory again a few seconds after it. That works with the game's own sound memory too, also for several at once. `examples/prophunt` uses them for its props:

```c
static fhu_voice cry[400];
int n = A->voice_cries(cry, 400);
if (n) A->voice_play("[BOT]Kenji", cry[rand() % n].id);
```

`voice_play` is host only. Who is too far away doesn't hear it, as with everything he says. `fh_fighter voices <who>` writes his own
into the log, `fh_fighter voices <who> play <number>` plays one, `fh_fighter voices <who> cry <0-248>` one of the others.

## The map's own objects (version 11)

`map_objects()` says how many objects the map has whose name is known, `map_object(i, &o)` where each one is and how big. `o.object` is the name for `prop_add` and `disguise`, "" when it can't be placed. The list takes a second or two at the
beginning of a match: until then `map_objects` returns -1. Every PC has the same objects, but don't rely on the same order: send names.

```c
fhu_map_object o;
for (int k = 0; k < A->map_objects(); k++) {                 /* one more barrel beside every barrel */
    float at[3];
    if (!A->map_object(k, &o) || !strstr(o.object, "Barrel")) continue;
    at[0] = o.x + 1; at[1] = o.y; at[2] = o.z;
    A->prop_add(o.object, at, 0, 1, FHU_PROP_SOLID);
}
```

## The map's boosts (version 9)

`boosts(out, max)` lists the glowing zones of Elimination and Skirmish maps: the kind (`FHU_BOOST_ATTACK`, `_SHIELD`, `_HEALTH`, `_SPEED`, `_BOUNTY`), whether
it can be taken now, its place, how long taking it needs and when it is back. `boost_move(i, x, y, z)` puts one somewhere else a second later, on every PC at the
same moment. It works there as it always does, and in the next match it is back at its own place. Host only. Maps of other modes have none (`boosts` returns 0).

```c
fhu_boost b[16];
int n = A->boosts(b, 16);
for (int i = 0; i < n && i < 16; i++) if (b[i].kind == FHU_BOOST_HEALTH) A->boost_move(i, me.x, me.y, me.z);
```

`fh_boosts` lists them in the console, `fh_boosts <number> me` brings one to you.

## Feats (version 9)

`give_feat(name, feat_id, slot)` puts any of the game's feats into a hero's feat slot 1-4 during a match (0 = the feat's own slot). The game
sends it to every PC and does it at the same moment, like its own test command does. Host only, main thread.

```c
fhu_feat f;
if (A->feat_find("Campaign_FeatPickup_FireStorm", &f) == 1) A->give_feat(A->local_name(), f.id, 0);
```

- `feat_get(i, &f)` goes through all 299 feats (i = 0, 1, ...): 1 = loaded in this match, 2 = not loaded now, 0 = past the last. `f.name` is the
  name in the menus, `f.slot` the feat's own slot, `f.cooldown` seconds.
- `feat_text(id, buf, len)` gives the feat's description in the game's language, and `ui->card` shows a feat's own picture when you give it
  the feat's id instead of a modifier's (`examples/survival` sells feats that way).
- `feat_find(name, &f)` takes the game's internal name (`FEAT00026_DoomBanner`, `Campaign_FeatPickup_Rage` ...) or the name in the menus.
- Any feat works on any hero: the heroes' own, the events' (`FEATEVENT...`) and the story's (`Campaign_...`). All of them are loaded in every match.
  Nearly all of the story's have slot 1, so give them other slots yourself if a hero should have more than one.
- A feat can only be used in a mode that has feats (Dominion, Elimination, Breach, the story ...). In Duel, Brawl and Hero Tactics the button does nothing,
  unless you call `rule("Feats", 1)`.
- Every hero has the animations of his own feats only. While `lock_feats` is on, a thrown, shot or aimed feat gets the real move of a hero who has it (the kunai throw, the bow in his hand);
  it is loaded when you give the feat, about 2 seconds (in a LAN match about 10: all PCs change over at the same moment, once each has it). Until then, for bots and for buffs, it is the hero's own closest one: his own throw, shout or signal. It happens on that animation's frame, and he can be hit out of it. If none of his is possible at that moment, the feat comes without one half a second later. Passive ones always work.
- `lock_feats(1)` locks everyone's feats, as the HUD shows: kills don't unlock any, and only a feat that `give_feat` put in can be used, at once and
  in any slot. The lock goes by the feat's number (`f.slot`): if the hero still has his own feat with the same number, that one is unlocked too, so
  put the first one into its own slot (slot 0), over his. Call it at `FHU_EV_MATCH_START`, before the heroes are in. `lock_feats(0)` gives the mode its own way back; every new
  match starts that way. Host only; the other PCs follow.
- `place_feat(name, slot, xyz)` sends an aimed feat (Catapult, Arrow Storm ...) that you gave to a place, as if its owner had aimed there. A feat for one fighter (Harsh Judgment ...) takes the one who stands there, up to 3 m away. It works for bots too, so a boss
  can call down a catapult on the player. Needs `lock_feats(1)`; 0 = the feat in that slot isn't aimed at a place. `fh_feat place <who> <slot> <at whom>` tries it.
- `feat_set(id, FHU_FEAT_COOLDOWN, seconds)` (version 11) gives a feat another cooldown for this match, for everyone who has it. The game's own is back after the match.
- A kunai, an arrow or a bomb is aimed by the player himself: the key, the crosshair, the click. It goes where the crosshair is, also with nobody there.
- `feat_left(name, slot)`: how often the feat can still be used, 0 = used up (the story's pickups: flasks, javelins ...), -1 = no limit.
- `fh_feat slots [who]` shows the four slots, `*` = unlocked. `fh_feat <who> <feat> [slot]` and `fh_feat list [text]` try it in the console. The log says when the game refuses a feat and why
  (`~ fight: ... was refused: cooldown`).

## Emotes (version 8)

- `emote_list(NULL, out, max)`: every emote of your hero (70 to 160), with name, id, `combat`, `paired` and the slot it is equipped in. The game has no pictures of emotes.
- `play_emote_id(id)`: your hero plays any of them, equipped or not. It borrows a slot while it plays; the equipped emote comes back afterwards. The combat ones start in guard mode only, as in the game.
- `load_emote(id)`: loads one before it is needed, so that it starts at once later. Do this for the emotes on your menu when the fight starts.
- `play_emote(FHU_EMOTE_*)`: one of the four equipped ones, the same as its button.
- A `paired` emote waits until somebody next to the hero answers.

All of it reaches the other PCs through the game's own input or at one moment of the fight, so LAN matches stay in sync. For somebody else on LAN an emote that isn't equipped starts about 2 seconds later, because every PC loads it first.

For a key of your own use `GetAsyncKeyState` in `FHU_EV_FRAME`, and only while `fighting()` is 1 (no game menu, no console).

`text_button(x, y, w, h, label)` in `fhu_ui` is a box with a centred text as an item. The example mod `examples/emotewheel` uses all of this: F5 opens a wheel of 8 favourites, with a page of all emotes.

## Moves (version 2)

Mods can change heroes' moves the same way OfflineTool's Moves tab and `fh_move` do. Check `api->version >= 2` first.

```c
uint64_t th, shu;
if (api->move_find("Warden", "Attack_TH_Strike", &th)) {
    float d;
    if (api->move_default(th, "damage", &d)) api->move_set(th, "damage", d * 1.5f);
    api->move_set(th, "speed", 125);                       /* 25% faster, the whole move */
    if (api->move_find("Shugoki", "Attack_TH_Strike", &shu))
        api->move_anim(th, shu);                           /* Shugoki's swing, when a Shugoki is in the match */
}
```

- Names: `move_find(hero, move, &id)` takes a hero's name ("Warden") or key and a move name as OfflineTool shows it. `move_name(id)`, `move_hero(id)`, `move_list(hero, attacks_only, ids, max)` and `hero_at(i)` list what exists. They read `movesets\movedb.json`, which comes with FHUnchained.
- Fields are the `fh_move fields` names: `speed` (%), `damage`, `stamina_damage`, `bleed`, `unblockable`, `undodgeable`, `stamina_cost`, `range`, `hyper_armor`, `length` (frames, 30 per second), `link<N>_start` / `link<N>_end` and the rest. Damage-type fields belong to the move's attack ability, so every move that uses that ability changes with it.
- `move_get(id, field, &v)` reads the value in the game now. The move has to be loaded, which means its hero is in the game. `move_default` gives the game's own value even while it is changed. Scale from `move_default`, not from `move_get`, so applying a change twice doesn't stack.
- `move_unset(id, field)` puts one field back; with field NULL it puts back everything mods changed on that move. `move_clear()` drops every change made by mods.
- Changes apply within a quarter second, last until the game closes, sit on top of the movesets files (`fh_move reload` keeps them) and are shared by all mods. Nothing is saved.
- LAN: every PC fights with the host's moves. On a PC that joined, set/unset/anim return 0; during a LAN match, changes wait for the match to end.

Version 3 adds which move each hero is doing: `player_move(name)` gives the move id now, and `FHU_EV_MOVE` comes every time a hero starts a move (walking, idling and getting hit are moves too, so it comes often). Read the id from the event's `data`:

```c
static void on_move(const fhu_event *e, void *u) {
    uint64_t id; memcpy(&id, e->data, 8);
    A->log("%s: %s", e->s, A->move_name(id));            /* e.g. "Attack_TH_Strike" */
}
```

The example mod `examples/movewatch` logs every move and adds `fh_movewatch` (each player's move now).

The example mod `examples/movetweak` adds `fh_movetweak <hero> <move> <field> <value>` and two game modes: `heavyhitters`, where every attack deals 1.5x damage, and `feints`, where every attack can be feinted.

### A whole move from another hero (version 6)

```c
uint64_t rh, bash;
A->move_find("Highlander", "Attack_RH_Strike", &rh);
A->move_find("Lawbringer", "Attack_Sprint_Strike_Close", &bash);
A->move_replace(rh, bash);       /* Highlander's right heavy is now Lawbringer's running attack */
A->move_replace(rh, 0);          /* its own again */
```

The fighter does the other hero's real move: its movement, hit, what it does to the target, timing, recoveries and follow-ups. The button and the conditions to start it stay the same. The other hero need not be in the match; their moves are loaded a moment after it starts. `move_anim` only swaps the animation. Two moves can be swapped with two calls. At most 48, the movesets files' included; the LAN rules above apply.

### Added links (version 4)

A move can get a copy of another move's link: where it goes and the button for it. That is how a light attack gets a feint, or a move gets a new chain. The same as OfflineTool's Feint box and "Add a link...".

```c
uint64_t ll, lh, t[16];
A->move_find("Warden", "Attack_LL_Strike", &ll);
A->move_find("Warden", "Attack_LH_Strike", &lh);
int n = A->move_links(lh, t, 16);          /* where the left heavy's links go: t[0] = Attack_LH_Feint, ... */
A->move_link(ll, lh, 0, -1, -1);           /* the left light gets the left heavy's link 0 (its feint) */
A->move_add_feint(ll);                     /* the same, the template chosen like the Feint box */
A->move_add_feints("Warden");              /* every loaded attack of Warden without a feint */
A->move_unlink(ll, 0, 0);                  /* everything a mod added to the left light */
```

- `k` is the link's index in `move_links` of the template (the game's order). `start` / `end` set the window in frames (30 per second); `-1, -1` keeps the copied link's window, cut at the move's end.
- The copy is tied to the new move: the button check works for it, not for the template.
- Only moves whose hero is in the game have links (`move_links` returns -1 otherwise); `move_add_feint(s)` only looks at loaded moves, so call it when the match has started (round 1).
- Up to 8 per move and 256 in all, the movesets files' included. A mod's line wins over the same line in the files. `move_clear` drops them with the other mod changes.

## Screens (the UI kit)

`add_screen("name", draw, user)` once at start, then `open_screen("name")` whenever it should show. Your `draw(ui, user)` is called every frame while it is open:

```c
static void draw(const fhu_ui *ui, void *user) {
    ui->begin(0.7f, 0);                       /* darken the game 70%, arrow keys up/down */
    ui->title("My screen", 0);
    if (ui->list_item(86, 306, 420, "Do it")) { /* activated: Enter or click */ }
    if (ui->list_item(86, 378, 420, "Close")) ui->close();
    static const fhu_legend back[] = { { FHU_KEY_ESC, "Back" } };
    if (ui->footer("What the selected item does.", back, 1) == 0 || ui->key(FHU_KEY_ESC)) ui->close();
    ui->end();
}
```

How the kit behaves:

- Positions are on the game's 1920x1080 menu stage. It is scaled and centred like the game's own menus, so the same numbers work at any resolution.
- The widgets are drawn with the game's own textures and fonts, read from the player's install. Your own pictures: see below.
- Focus works like the game's menus: arrow keys move it, the mouse takes it when it moves, and Enter or a click activates. Hover and click sounds play by themselves.
- Esc belongs to your screen: nothing closes it unless you call `ui->close()`. Check `ui->key(FHU_KEY_ESC)` if Esc should close it. From outside your `draw`, `close_screen()` does the same.

| Widget | What it is |
|---|---|
| `title(text, centred)` | the page title |
| `text(x, y, font, text, alpha, wrap)` / `text_width` | plain text (`FHU_FONT_*`) |
| `list_item(x, y, w, label)` | a main menu row; 1 = activated |
| `option(x, y, w, label, value, arrows)` | a settings row; returns -1 / +1 when its value arrows or left/right are used |
| `card(x, y, w, h, id, title, sub, desc, drawback, number)` | a modifier card with its icon (300x470 looks right); 1 = activated |
| `footer(desc, legend, n)` | the description line and the key legend at the bottom right; returns the clicked legend item |
| `focused()` | which item has the focus (in drawing order) |
| `key(k)` | a key pressed this frame (`FHU_KEY_ENTER`, `ESC`, `1`-`5`, `MOUSE`) |
| `key_down(k)` | version 9: 1 as long as the key is held down, for moving something: the same keys, or a letter like `'W'` (`examples/mapedit`) |

### Your own pictures (version 6)

```c
static int g_logo;
/* in fhu_mod_init */
if (api->version < 6) return 1;
g_logo = api->image_load("mymod/logo.png");     /* = FHUnchained\mods\mymod\logo.png */
/* in the draw function */
ui->image(g_logo, 133, 290, 600, 0, 1.0f);      /* 600 wide, the height from its shape */
if (ui->image_button(g_logo, 133, 560, 300, 0)) { /* activated */ }
```

| Function | What it does |
|---|---|
| `api->image_load(file)` | loads a picture from the mods folder; returns its number, 0 = refused (only paths inside the mods folder) |
| `api->image_size(img, &w, &h)` | 1 = ready, 0 = still being read, -1 = failed |
| `ui->image(img, x, y, w, h, alpha)` | draws it; `w` or `h` 0 = from its shape |
| `ui->image_part(img, x, y, w, h, u0, v0, u1, v1, rgba)` | draws a part of it (0-1 from the top left), for sheets with many icons; `rgba` 0xRRGGBBAA colours it, 0xFFFFFFFF leaves it as it is |
| `ui->image_button(img, x, y, w, h)` | a picture that can be picked with the arrow keys, Enter or the mouse; 1 = activated |

- PNG (with transparency), JPG, BMP, TIFF and the first frame of a GIF. At most 4096 pixels a side and 256 pictures for all mods together.
- Loading runs in the background, so load everything in `fhu_mod_init`. Until a picture is ready, nothing is drawn.
- If a picture doesn't show, look in `fh_console.log`: it names the file and the reason.
- Big pictures drawn small stay smooth. For sharp results at 4K, make a picture about twice as big as its size on the 1920x1080 stage.
- For other files (text, settings) use `api->mod_dir`: your folder is `mod_dir` + `\mods\mymod`.

The example mod `examples/imagedemo` (`fh_imagedemo`) shows all of it.

### Options pages (version 5)

The pieces of the game's own Options pages (Esc > Options > Display), the same ones the in-game tool (`fh_overlay`) is built from. Rows are 48 high. `FHU_OPT_X`, `FHU_OPT_Y`, `FHU_OPT_W` and `FHU_OPT_ROW` give the game's layout: rows at x 76.5, 1255 wide, 53 apart from y 295.5. Ten rows fit above the footer, and the TIPS box goes on their right.

```c
static int  g_mode = 1, g_on = 1;
static float g_speed = 100;
static char g_name[32] = "Champion";
static void draw(const fhu_ui *ui, void *user) {
    static const char *modes[] = { "Off", "Normal", "Hard" };
    const char *tip = "";
    ui->begin(0.78f, 0);
    ui->page_title("My mod");
    float x = FHU_OPT_X, y = FHU_OPT_Y, w = FHU_OPT_W;
    ui->choice(x, y, w, "Mode", modes, 3, &g_mode);
    if (ui->focused() == 0) tip = "How hard it gets. Off = the game as it is.";
    y += FHU_OPT_ROW;
    ui->toggle(x, y, w, "Sounds", &g_on);                 /* the game's toggle box */
    y += FHU_OPT_ROW;
    ui->slider(x, y, w, "Speed (%)", &g_speed, 25, 200, 5, 0);
    y += FHU_OPT_ROW;
    ui->edit(x, y, w, "Name", g_name, sizeof(g_name), "-");
    ui->tips(tip);
    static const fhu_legend back[] = { { FHU_KEY_ESC, "Back" } };
    int back_now = ui->footer(tip, back, 1) == 0 || ui->key(FHU_KEY_ESC);
    if (back_now && !ui->editing()) { A->ui_sound(2); ui->close(); }   /* Esc while typing ends the typing only */
    ui->end();
}
```

| Widget (version 5) | What it is |
|---|---|
| `choice(x, y, w, label, choices, n, &cur)` | a choice row with the value arrows; for 2-20 choices the game's boxes under the value: the mouse over a box shows that choice and blinks it, a click picks it. 1 = `cur` changed |
| `toggle(x, y, w, label, &on)` | the game's toggle box (Enter, a click or left/right flips it); 1 = flipped |
| `slider(x, y, w, label, &value, lo, hi, step, decimals)` | the number and the game's bar; the arrows or left/right step it; 1 = changed |
| `edit(x, y, w, label, buf, len, empty_text)` | a text row: Enter or a click edits it in place, Enter saves, Esc cancels; 1 = `buf` has the new text |
| `editing()` | 1 while an edit row has the keys (leave Esc to it, as above) |
| `heading(x, y, text)` | a section heading (the game's list header, 48 px) |
| `page_title(text)` | the Options pages' title with the gold marker |
| `tips(text)` | the TIPS box right of the rows |
| `list_begin(id, x, y, w, h, row_h, count, focus_row, &first, &last)`, `list_row_y(i)`, `list_end()`, `skip(n)` | a scrolling list with the game's scroll bar: draw rows `first`..`last` at `list_row_y(i)` and call `skip(1)` for each of the others, so the arrow keys still reach them |

`ui_sound(2)` plays the menus' back sound (version 5).

### Objectives (version 9)

`ui->objective(x, y, w, text, state)` draws one objective like the story's and arcade's list: the game's check mark (state 0 to do, 1 done,
2 failed) and the text on a dark band; it returns the row's height. `ui->objective_title(x, y, text)` is the heading above them. The game shows
its own at `FHU_OBJ_X`, `FHU_OBJ_Y`. Both work on a HUD (`add_hud`) and on screens.

```c
static void hud(const fhu_ui *ui, void *u) {
    float y = FHU_OBJ_Y;
    ui->objective_title(FHU_OBJ_X, y, "Wave 3");
    y += 62;
    y += ui->objective(FHU_OBJ_X, y, 520, "Defeat the enemies 2/4", 0) + 4;
    ui->objective(FHU_OBJ_X, y, 520, "Take no damage  +55", 2);
}
```

### Markers in the world (version 9)

`ui->marker(x, y, z, text, 0xRRGGBBAA)` puts a small diamond on a place of the map, with a text under it (NULL = none). The place is in metres like
`player_info` gives it; add about 2.3 to `z` for a point above a hero's head. When the place isn't in the picture, an arrow on a ring around the middle shows the way.
`ui->to_screen(x, y, z, &sx, &sy)` only says where it is, for your own drawing. Both return 1 = in the picture, 0 = not, -1 = no camera. On a HUD and on screens.

```c
static void hud(const fhu_ui *ui, void *u) {               /* where the enemies' officers stand */
    float at[8][3];
    int n = A->soldier_list(2, at[0], 8);
    for (int i = 0; i < n && i < 8; i++) ui->marker(at[i][0], at[i][1], at[i][2] + 2.3f, NULL, 0xFFFFE9FF);
}
```

`ui->line(a, b, thick, 0xRRGGBBAA)` (version 10) draws a line between two places of the map, for boxes, ways and borders. The part behind the camera is cut off. On a HUD and on screens.

### The mouse (version 10)

`ui->mouse(&m)` gives the mouse on a screen: `x y` on the 1920 x 1080 stage, `dx dy` how far it moved since the last picture, `wheel`, `down` and `pressed` (1 left, 2 right, 4 middle button).
Call `ui->mouse_look()` in every picture in which the mouse turns something: the cursor stays where it is then, and `dx dy` go on without an end of the screen. `key()` and `key_down()` take
letters and `FHU_KEY_SHIFT`, `_CTRL`, `_SPACE`, `_DELETE` and `_TAB` now, also in a footer's legend: they are shown with the game's own pictures of these keys. In the footer's description line you can put them into the
text: `"{RMB} hold: look   {W}{A}{S}{D} fly"` (letters, `1` - `5`, `SHIFT`, `CTRL`, `SPACE`, `DEL`, `TAB`, `ENTER`, `ESC`, `LMB`, `RMB`, `WHEEL`).

```c
static fhu_camera cam;                                       /* from camera_get when the screen opened */
static void fly(const fhu_ui *ui, void *u) {
    fhu_mouse m;
    ui->begin(0, 0);
    ui->mouse(&m);
    if (m.down & 2) { ui->mouse_look(); cam.heading += m.dx * 0.12f; cam.pitch -= m.dy * 0.12f; }
    float h = cam.heading * 0.0174533f, v = (float)(ui->key_down('W') - ui->key_down('S')) * 0.1f;
    cam.x += v * sinf(h); cam.y += v * cosf(h);
    A->camera_set(&cam);
    if (ui->key(FHU_KEY_ESC)) { A->camera_set(NULL); ui->close(); }
    ui->end();
}
```

### Your own rows (version 9)

`ui->tile(x, y, w, h)` is an empty item with the game's dark band and focus frame: draw your own texts on it afterwards. 1 = activated.
`ui->icon(id, x, y, size, alpha)` draws the picture of a modifier or a feat (also on a HUD). The shop of `examples/survival` is made of them:

```c
if (ui->tile(86, y, 620, 66)) bought = i;
ui->icon(c->id, 96, y + 5, 56, 1.0f);
ui->text(170, y + 17, FHU_FONT_VALUE, c->name, 1.0f, 0);
```

## Running commands (version 7)

`command("fh_looks 1")` runs one console line as if it had been typed: Unchained's own `fh_` commands, other mods' commands and the game's own console commands. That is how a mod reaches everything that has a command but no function of its own here, for example Mixed looks (`fh_looks`), the other characters' moves (`fh_npcmoves guardian`), the launch-era movesets (`fh_oldmoves on`), the menu scene (`fh_menuscene 49`) or the match options (`fh_maxplayers 8`). It works from any thread. The line runs at the console's next update (a frame later), and what it prints goes to the console and `fh_console.log`. It returns 1 when the line was queued, and 0 if the line was empty, longer than 500 characters, or more than 64 lines were already waiting.

The example mod `examples/commanddemo` adds `fh_bossmode 1|0`, which switches on the Breach guardian's moves and Mixed looks with one command.

## A HUD on the game (version 7)

`add_hud("name", draw, user)` draws something on the game all the time, without taking any input: a score, a timer, names. `draw(ui, user)` runs every frame on the render thread while no menu of the overlay is open (in a match also not over the game's own menus or the console). Only the drawing pieces work there: `text`, `text_width`, `image`, `image_part` and the new `rect(x, y, w, h, 0xRRGGBBAA)` (a filled box), on the same 1920 x 1080 stage as screens; there is no `begin` / `end`, and the other pieces do nothing. Draw nothing to show nothing. The same name again replaces the function, `draw` NULL removes it. `rect` also works in screens. `commanddemo` shows BOSS MODE this way.

Unchained itself uses the same layer for the move names (`fh_movelog`, Settings > Move names on screen).

## The game's own HUD (version 10)

Four functions change what the game shows itself, on this PC, until the match ends:

- `hud_text(FHU_HUD_ROUND, "WAVE 3")` and `hud_text(FHU_HUD_TIMER, "2 LEFT")`: your texts in the bar at the top, instead of "ROUND 1/3" and the timer. NULL = the game's own again. There is room
  for about 12 letters.
- `hud_score(0, 55)`: the number beside the crest of the player's side (0) or the other one (1); -1 = the game's own again.
- `hud_side(name, side)`: where the portrait of a fighter is: 0 = with the player, 1 = on the other side, -1 = nowhere, 2 = as the game has it.
- `hud_show(part, 0)`: a whole part goes away as if a menu came, 1 = it comes back: `FHU_HUD_TOP`, `_MAP`, `_FEATS`, `_CHAT`, `_KILLS`, `_FIGHTERS` (health bars, names and marks), `_FIGHT` (the
  guard), `_RETICLE`.

They cost nothing when nothing changes, so call them whenever you draw your HUD. On LAN every PC sets its own.

```c
static void hud(const fhu_ui *ui, void *u) {                 /* a mode with waves */
    char t[32];
    snprintf(t, sizeof(t), "WAVE %d", 3);
    A->hud_text(FHU_HUD_ROUND, t);
    A->hud_score(1, 4);
}
```

Mods' own HUDs are hidden while the scoreboard is shown.

## Controller

Your screens need nothing extra for a controller. The d-pad and left stick move like the arrow keys, A confirms like Enter (`FHU_KEY_ENTER`), B goes back like Esc (`FHU_KEY_ESC`), and LT works as key 1 (`FHU_KEY_1`, the Options pages' apply). If your footer names key 2, the controller's X is that key. `key(FHU_KEY_UP)` and the others tell the arrow keys, d-pad and left stick, `set_focus(index)` moves the focus (a grid, a wheel). The keys in your `footer` legends turn into the controller's buttons by themselves while a controller is used (Xbox or PlayStation pictures, as set in the game's Control Icon Display).

`pad(&p)` (version 8) reads the controller itself: the held buttons and both sticks, also while your screen is open. Use it in `FHU_EV_FRAME` for a button of your own, with `fighting()` so it doesn't react in menus. The game uses nearly every button alone; both sticks pressed (L3 + R3) or Back with another button are free. `emotewheel` opens with L3 + R3 and points with a stick.

## Keeping something between sessions (version 9)

`save_set("mymod", "best", "12")` keeps a text, `save_get("mymod", "best", buf, sizeof(buf))` reads it back (1 = there was one). Everything is in
`FHUnchained\save\mods.ini`, one section for each mod. One line of up to 1000 characters for each value, NULL removes it. Use it for records and options; what belongs to
one match only stays in your variables.

## Game modes

`add_gamemode("name", "description")` makes `fh_gamemode name` available to the host, and OfflineTool's Settings tab lists it. The host picks it for the session (every start begins on the normal game), and players who join get it. Read it with `gamemode()`, or watch `FHU_EV_GAMEMODE`. Check it in your events, because a mode only applies while it is selected.

## LAN messages

**`share("name", &S, sizeof(S))` (version 11) is all most modes need.** Call it once in `fhu_mod_init`. S is a struct of yours, up to 600 bytes, without pointers. What the host writes into it is on every other PC a moment later, also on one
that joins in the middle, and `FHU_EV_SHARE` says so there. Only the host changes it, on the main thread; everybody reads it. A PC that joined sees the last state until the host changes it, so let the host set it back when the match is over.

What a player wants goes the other way, with `lan_send`:

`lan_send("channel", data, len)` sends up to 600 bytes to the mod on every other PC that has the same channel open. They arrive as `FHU_EV_LAN`. Messages can be lost, but rarely on a LAN. If something must arrive, have the receiver answer, or send it again until it does.

The host decides, the other PCs show: that is the simplest way to make a mode for several players. `examples/prophunt` does it with `share`. `examples/survival` sends each player a struct of his own (every shop is different), by hand:

- The host runs the rules. A few times a second he sends every PC what it has to show, as one struct with everything in it. A lost one doesn't matter, the next is
  there 200 ms later. His own screen is drawn from the same struct, so all PCs run the same drawing code.
- A joined PC sends what its player chose ("buy the second offer") with a number, again and again until the host's struct has that number. The host does
  each number once.
- Take texts from the PC's own game (`feat_get`, `feat_text`, `modifier_find`) and send only ids: the languages can differ, and the message stays small.
- `give_feat`, `give_modifier`, `respawn`, `soldier_add` and the others work for any player by name, but only when the host calls them.

`tests/unit/test_survival_lan.c` runs the mod twice, as host and as joined PC, with every third message lost. That is a quick way to test such a mode with one PC.

**Why a LAN match ends with "Recovering game state".** Every PC calculates the whole fight itself, and once a second they compare everything in it, to the last bit. A difference, however small, makes the game go back a second and try again; the
second time it ends the match. The functions of this API that change the fight (`teleport`, `rule`, `free_for_all`, `prop_add` ...) take care of that: they happen in the same step of the fight on every PC. So:

- Change the fight only through the API, on the host. Your own writes into the game's memory, on one PC, end the match.
- The fight goes back a few steps and does them again whenever the other player's input comes late. What the API does is made for that. A count of your own of "this has happened" is not: decide by the events and by `player_info`.
- Numbers that go to another PC and into the fight there have to arrive exactly. Round once, send that, and let the host use the value it has sent: `(int)(3.33f * 1000)` is 3329 for some values, and one millimetre a second is
  enough. A `float` sent as its four bytes is the same everywhere; `share` and `lan_send` do that with a struct.
- PCs don't leave a match together. The one that is out first still gets messages of the old match for some seconds, perhaps until its next one begins. Put the round or a number of your own into them, or use `share`, which
  belongs to one match.
- Don't count on "the other PC has it by now" after a fixed time. Let it answer.
- Keep what you only draw or play (HUD, sounds, the camera) apart from it: that may be different on every PC.
- After a stop, `game_internal.log` has "Snapshot mismatch @ 72000 ms", the step that differed. `fh_lan report 1` (developer, on both PCs before the match) then writes `fh_snap_72000.xml` into the game folder: the game's own list of what was in that step. Compare
  the two files, the first line that differs is the thing.

**Two games on one PC.** `tests/live/fhtwo.py` starts a second For Honor from a second folder (hard links to the big files, so it takes 300 MB) and lets both play a LAN match without anybody at the keyboard: `python tests/live/fhtwo.py play Duel`,
then `fhtwo.py a <command>` and `fhtwo.py b <command>` for the console of each. `fh_pad 0 100 0 1000` pushes a controller's stick for a second, and the other game sees that player walk. The whole of `fhtwo_modes.py` is an example.

Two games on one PC answer each other at once, and most faults of a LAN mode only show when they don't. `fh_lan lag 70 40` on both makes everything the game sends leave 70 to 110 ms later, as over a slow Wi-Fi (`fh_lan lag 0` = off again;
the tests do it with the environment variable `FHTWO_LAG="70 40"`). `fh_lan slow 12` lets a PC that joined need 12 seconds longer to load a character. Test every role on both PCs (who is the seeker, who the prop), let the joined PC leave
first, and play a plain match right after yours.

## All functions

H = host only: on a PC that joined it returns 0. M = main thread only (events, commands, `after`). Everything else may be called from any thread. The number is the version it came with.

| Function | What it does | Who | Since |
|---|---|---|---|
| `log`, `print` | a line in `fh_console.log`; a line in the console | | 1 |
| `add_command` | a console command of yours | | 1 |
| `on` | call me when this happens | | 1 |
| `after` | call me once, later | | 11 |
| `command` | run a console line | | 7 |
| `is_host`, `in_match`, `fighting` | does this PC decide; is there a match; is the player fighting, not in a menu | | 1, 8 |
| `local_name`, `local_team` | this PC's player | | 1 |
| `players`, `player_info` | who is there; how he is and where | | 1, 8 |
| `player_feat`, `player_move` | the feat in a slot; the move he does now | M (feat) | 8, 3 |
| `round_number`, `round_wins`, `rounds_to_win` | the score of the match | | 1 |
| `add_gamemode`, `gamemode` | a mode for `fh_gamemode`; the one that is on | | 1 |
| `lan_send`, `share` | a message to the other PCs; a struct that is the same everywhere | | 1, 11 |
| `save_get`, `save_set` | a text kept between sessions | | 9 |
| `modifier_count`, `modifier_get`, `modifier_find` | the arcade modifiers | | 1 |
| `give_modifier` | gives or takes one | H | 1 |
| `add_health`, `add_stamina` | more or less of it, at the same moment on every PC | H | 8 |
| `teleport`, `kill`, `set_health`, `set_stamina`, `set_timer` | the game's own match events | H M | 8 |
| `respawn` | a fallen hero comes back | H M | 9 |
| `hold_round`, `keep_round`, `end_round` | the winner scene waits; a team can't win; a team has won | H | 1, 9, 11 |
| `free_for_all` | everyone against everyone | H | 9 |
| `rule`, `fighter_rule` | what everybody / one fighter may do | H | 9, 11 |
| `hide_fighter`, `mute_fighter`, `disguise` | nobody sees him; nobody hears him; he looks like an object | H M | 11 |
| `max_health`, `jump` | his greatest health; he jumps | H M | 11 |
| `outline` | the game's outline around a fighter or object, on this PC | M | 11 |
| `voice_lines`, `voice_play` | what a hero can say; he says it | M, H (play) | 11 |
| `voice_cries` | the battle cries of all heroes, for `voice_play` | - | 12 |
| `input_block` | keys that do nothing, on this PC | M | 11 |
| `pad` | the controller | M | 8 |
| `play_emote`, `play_emote_id`, `emote_list`, `load_emote` | emotes of this PC's hero | M | 8 |
| `feat_get`, `feat_find`, `feat_text` | the game's feats | M | 9 |
| `feat_set` | a feat's cooldown | H M | 11 |
| `give_feat`, `lock_feats`, `place_feat`, `feat_left` | a feat into a slot; only given ones work; one goes off at a place; how often it can still be used | H M | 9 |
| `bot_add`, `bot_add_as`, `bot_remove`, `bot_change`, `bot_kind` | bots during a match; the characters there are | H M | 9 |
| `soldier_add`, `soldiers`, `soldiers_kill`, `soldier_list` | soldiers and officers | H (add, kill) | 9 |
| `boosts`, `boost_move`, `start_places` | the map's boosts and start places | M, H (move) | 9 |
| `prop_add`, `prop_move`, `prop_remove`, `props_save`, `props_load` | objects put into the match; a layout as a file | H M | 9 |
| `prop_draft` | an object that is still being placed: only on this PC | H M | 12 |
| `prop_tilt`, `prop_tilted` | how an object leans | H M | 13 |
| `prop_link`, `props_usable` | what a placed lever moves; the switch for things to use | H M | 14 |
| `prop_get`, `prop_name`, `prop_bounds` | the ones that are there; all names; how big one is | M | 9, 10 |
| `map_objects`, `map_object` | the map's own objects | M | 11 |
| `trace` | what is on a line through the map | M | 10 |
| `camera_get`, `camera_set` | this PC's camera | | 10 |
| `add_screen`, `open_screen`, `close_screen`, `screen` | screens with the UI kit | | 1 |
| `add_hud`, `image_load`, `image_size`, `ui_sound` | a HUD of yours, your pictures, the menus' sounds | | 7, 6, 1 |
| `hud_show`, `hud_text`, `hud_score`, `hud_side` | the game's own HUD, on this PC | | 10 |
| `hero_at`, `move_list`, `move_find`, `move_name`, `move_hero` | heroes and their moves | | 2 |
| `move_get`, `move_default`, `move_set`, `move_unset`, `move_clear`, `move_anim`, `move_replace` | a move's values, its animation, a whole other move | H (changes) | 2, 6 |
| `move_links`, `move_link`, `move_unlink`, `move_add_feint`, `move_add_feints` | what a move goes on to | H (changes) | 4 |

## Versions

`api->version` is the API version of the Unchained build that loaded you, and `api->size` is the size of its table. New functions are only ever added at the end, so a mod built for version 1 keeps working with later builds. Version 2 added the moves functions, version 3 the move event and `player_move`, version 4 the added links (`move_link` ... `move_add_feints`), version 5 the Options page pieces (`choice` ... `skip` in `fhu_ui`) and the back sound, version 6 a folder per mod, your own pictures (`image_load`, `image` ... `image_button` in `fhu_ui`) and `move_replace`. Version 7 added `command`, `add_hud` and `rect` in `fhu_ui`, version 8 the kill, soldier, feat, score and respawn events, `player_info`, `player_feat`, `add_health`, `add_stamina`, `teleport`, `kill`, `set_health`, `set_stamina`, `set_timer`, the emotes, `fighting`, `pad`, and `text_button` and `set_focus` in `fhu_ui`, version 9 `bot_add`, `bot_remove`, `give_feat`, `feat_get`, `feat_find`, `feat_text`, `keep_round`, `respawn`, `lock_feats`, `rule`, `boosts`, `boost_move`, `free_for_all`, `start_places`, `bot_add_as`, `bot_kind`, `place_feat`, `feat_left`, `soldier_add`, `soldiers`, `soldiers_kill`, `soldier_list`, `save_get`, `save_set`, and `objective`, `objective_title`, `tile`, `icon`, `to_screen` and `marker` in `fhu_ui`, version 10 `prop_bounds`, `camera_get`, `camera_set`, `trace`, `hud_show`, `hud_text`, `hud_score`, `hud_side`, and `mouse`, `mouse_look`, `ray` and `line` in `fhu_ui`, with more keys for `key` and `key_down`, version 11 `fighter_rule`, `hide_fighter`, `disguise`, `outline`, `voice_lines`, `voice_play`, `input_block`, `end_round`, `map_objects`, `map_object`, `share`, `after`, `feat_set`, `mute_fighter`, `max_health`, `jump` and the events `FHU_EV_AREA` and `FHU_EV_SHARE`, version 12 `voice_cries`, `prop_draft` with `FHU_PROP_DRAFT` and the rule `Hold` for `fighter_rule`. Check `version` in `fhu_mod_init` if you need something newer.

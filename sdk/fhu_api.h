/* fhu_api.h: the For Honor: Unchained modding API (C, any compiler that makes Windows x64 DLLs).
 *
 * A mod is a DLL in the mods folder that exports the function below. Give it a folder of its own,
 * FHUnchained\mods\yourmod\yourmod.dll (the DLL has the folder's name), with its pictures and other
 * files next to it. A DLL straight in the mods folder (mods\yourmod.dll) works too.
 *
 *     int fhu_mod_init(const fhu_api *api);      return 0 = loaded, anything else = refused
 *
 * Keep the api pointer: it stays valid until the game closes. Nothing is called at the end: save what must be kept when it changes.
 *
 * Versions: api->version is FHU_API_VERSION of the Unchained build that loaded you. New
 * functions are only ever added at the end of fhu_api / fhu_ui, so a mod built for version N
 * works with any later build. Check api->version >= the version you need in fhu_mod_init.
 *
 * Threads: every event and command callback runs on the game's main thread, one at a time.
 * Screen draw callbacks run on the render thread, inside the overlay frame: only use the ui
 * functions and your own data there (pass results to the main thread yourself, e.g. a flag).
 *
 * LAN: every PC in a match needs the same mods. Things that change the fight (modifiers, the
 * round hold) are host-only; clients ask the host with lan_send and the host's mod acts.
 */
#ifndef FHU_API_H
#define FHU_API_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#define FHU_API_VERSION 14     /* 2 (2026-12-10): moves (move_find ... hero_at); 3: FHU_EV_MOVE, player_move;
                                  4 (2026-12-11): added links (move_link ... move_add_feints);
                                  5 (2026-12-12): the Options page pieces in fhu_ui (choice ... skip), ui_sound 2;
                                  6 (2026-12-16): a folder per mod, own pictures (image_load, fhu_ui image ...),
                                  move_replace;
                                  7 (2026-12-18): command (any console line, like typed), add_hud;
                                  8 (2026-12-19): the fight: kill, soldier, feat, score and respawn events,
                                  player_info, player_feat, add_health, add_stamina; FHU_EV_DEATH now
                                  comes when the hero dies (before: when he came back);
                                  9 (2026-12-22): bot_add, bot_remove (bots during a match), give_feat, feat_get,
                                  feat_find, feat_text, keep_round, respawn, lock_feats, place_feat, rule, boosts, boost_move,
                                  free_for_all, start_places, FHU_EV_HIT, bot_add_as, soldier_add, feat_left,
                                  soldier_list, save_get, save_set, bot_change, prop_add ... props_load;
                                  fhu_ui objective, objective_title, tile, icon, to_screen, marker, key_down;
                                  10 (2026-12-25): prop_bounds, camera_get, camera_set, trace, hud_show, hud_text,
                                  hud_score, hud_side; fhu_ui mouse, mouse_look, ray, line, more keys;
                                  11 (2026-12-26): fighter_rule, hide_fighter, disguise, outline, voice_lines, voice_play,
                                  input_block, end_round, map_objects, map_object, share, after,
                                  feat_set, mute_fighter, max_health, jump; FHU_EV_AREA, FHU_EV_SHARE;
                                  12 (2026-12-26): voice_cries, prop_draft (FHU_PROP_DRAFT); voice_play for them; fighter_rule Hold; FHU_EV_PLAYER_LEAVE;
                                  13 (2026-12-28): prop_tilt, prop_tilted, FHU_PROP_BREAKS;
                                  14 (2026-12-28): FHU_PROP_USE, prop_link, props_usable, FHU_EV_LEVER */

/* ---- events (api->on) ---------------------------------------------------------------------- */
enum fhu_event_type {
    FHU_EV_FRAME = 1,       /* every frame (main thread)                                         */
    FHU_EV_MATCH_START,     /* a match is loading (before round 1)                               */
    FHU_EV_ROUND_START,     /* a round begins: a = round number (1, 2, ...)                      */
    FHU_EV_ROUND_END,       /* a round was won: a = winning team (0 = draw), b = round number,
                               c = 1 if this round ended the match. The winner is standing now:
                               hold_round(1) keeps the game here until hold_round(0).            */
    FHU_EV_ROUND_OVER,      /* the round-end scene is over (fade to the next round or the end)   */
    FHU_EV_SPAWN,           /* a hero spawned: a = team, b = 1 player / 2 bot, s = name          */
    FHU_EV_DEATH,           /* a hero died:    a = team, b = 1 player / 2 bot, s = name. FHU_EV_KILL
                               says who did it. (Before version 8 it came at the respawn instead.) */
    FHU_EV_PLAYER_JOIN,     /* a hero with a new name spawned for the first time this match:
                               a = team, b = 1 player / 2 bot, s = name                          */
    FHU_EV_FLOW,            /* the game posted a flow message: s = its name (menus, sessions)    */
    FHU_EV_LAN,             /* a mod message came from another PC: s = channel, data/len = bytes,
                               a = 1 if it came from the host                                     */
    FHU_EV_GAMEMODE,        /* the game mode changed: s = its name ("" = normal game)            */
    FHU_EV_MOVE,            /* version 3: a hero started a move: a = team, b = 1 player / 2 bot,
                               s = name, data = the move id (uint64_t, 8 bytes; api->move_name) */
    /* ---- version 8 (data = a struct below; valid during the callback only) ---- */
    FHU_EV_KILL,            /* a hero was killed: s = the killer's name, a = his team, b = his kind (1 player,
                               2 bot, 3 a soldier or captain, 0 = nobody: a fall, fire ...), c = the victim's
                               kind, data = fhu_pair (who = the killer, other = the victim). A push off a
                               ledge counts for the one who pushed, as in the game                */
    FHU_EV_SOLDIER_DEATH,   /* the same for a soldier, captain or other fighter that isn't a hero    */
    FHU_EV_FEAT,            /* a hero used a feat: a = team, b = kind, c = slot 1-4 (0 = not one of his four),
                               s = name, data = fhu_feat                                          */
    FHU_EV_SCORE,           /* the game scored something: a = team, b = kind, s = name, c = FHU_SCORE_* (or
                               another number of the game's), data = fhu_pair (who, and the other one if
                               there is one)                                                       */
    FHU_EV_RESPAWN,         /* a hero came back during the round (Dominion, Breach, training): a, b, s as
                               FHU_EV_SPAWN. FHU_EV_SPAWN is his first time in the match or round   */
    /* ---- version 9 ---- */
    FHU_EV_HIT,             /* an attack, feat or projectile reached somebody: s = the attacker's name, a = his team, b = his kind,
                               c = FHU_HIT_*, data = fhu_hit. For every fighter, soldiers too              */
    /* ---- version 11 ---- */
    FHU_EV_AREA,            /* an area of effect begins: a bomb goes off, a banner stands, a stone of the catapult lands. s = whose it is ("" =
                               nobody's), a = his team, b = his kind, data = fhu_area                     */
    FHU_EV_SHARE,           /* a PC that joined: what the host shares under the name s has changed (api->share)  */
    /* ---- version 12 ---- */
    FHU_EV_PLAYER_LEAVE,    /* somebody is no longer in the match: a = team, b = 1 a player whose PC left (LAN) / 2 a bot taken out, s = name.
                               players() doesn't have him any more. Not for this PC's own player, and not when the match ends */
    /* ---- version 14 ---- */
    FHU_EV_LEVER,           /* somebody pulled a placed lever (FHU_PROP_USE): a = the lever's number (prop_add), b = what it moves (0 = nothing), c = 1 a gate opens / 0 */
    FHU_EV_COUNT
};

typedef struct fhu_event {
    int type;               /* enum fhu_event_type */
    int a, b, c;
    const char *s;          /* text (never NULL, "" when unused); valid during the callback only */
    const void *data;       /* FHU_EV_LAN bytes; valid during the callback only                 */
    int len;
    uint32_t sim_ms;        /* simulation time when it happened (0 outside a match)              */
} fhu_event;

typedef void (*fhu_event_fn)(const fhu_event *e, void *user);
typedef void (*fhu_command_fn)(const char *args, void *user);
typedef void (*fhu_after_fn)(void *user);        /* version 11: after */

/* ---- data ------------------------------------------------------------------------------------ */
/* version 8: FHU_EV_SCORE's c (the game's ScoringType, the ones for a fighter) */
enum fhu_score { FHU_SCORE_ASSIST = 6, FHU_SCORE_NEAR_KILL = 7, FHU_SCORE_EXECUTION = 8, FHU_SCORE_DEFEND = 9,
                 FHU_SCORE_CAPTURE = 10, FHU_SCORE_DAMAGE = 31 };
/* version 8: play_emote (the game's ActorEmote) */
enum fhu_emote { FHU_EMOTE_COMBAT_1 = 2, FHU_EMOTE_COMBAT_2 = 1, FHU_EMOTE_FREE_1 = 3, FHU_EMOTE_FREE_2 = 4,
                 FHU_EMOTE_PAIRED = 6 /* answer another player's paired emote */ };
typedef struct fhu_emote_info {                 /* emote_list */
    uint64_t id;            /* for play_emote_id */
    char name[64];          /* as in the menus, in the game's language ("" = it has none) */
    int32_t combat;         /* 1 = a combat emote (in guard mode), 0 = free roam */
    int32_t slot;           /* 1-4 = the player has it equipped, 0 = not */
    int32_t paired;         /* 1 = for two: your hero waits until somebody next to him answers */
} fhu_emote_info;
typedef struct fhu_pair {                       /* FHU_EV_KILL, FHU_EV_SOLDIER_DEATH, FHU_EV_SCORE */
    char who[48];   int32_t who_team, who_kind;     /* kind: 0 nobody, 1 player, 2 bot, 3 soldier ...; "" = no name */
    char other[48]; int32_t other_team, other_kind;
} fhu_pair;
/* version 9: FHU_EV_HIT's c */
enum fhu_hit_result { FHU_HIT_MISSED = 0, FHU_HIT_HIT = 1, FHU_HIT_BLOCK = 2, FHU_HIT_SUPERIOR = 3 /* a superior block: the attacker is thrown back */,
                      FHU_HIT_DEFLECT = 4, FHU_HIT_PARRY = 5, FHU_HIT_DODGE = 6 };
typedef struct fhu_hit {                        /* FHU_EV_HIT */
    char who[48];   int32_t who_team, who_kind;     /* the attacker; kind as in fhu_pair, 0 = nobody */
    char other[48]; int32_t other_team, other_kind; /* whom it reached: with FHU_HIT_PARRY he is the one who parried */
    int32_t result;         /* FHU_HIT_* */
    float damage;           /* health it took (a block can take some too) */
    uint64_t move;          /* the attacker's move (api->move_name), 0 = unknown */
} fhu_hit;
/* version 9: an object a mod put into the match (prop_add) */
/* what it does (prop_add's solid). version 10: spikes, fire and wall */
enum fhu_prop_kind { FHU_PROP_SEEN, FHU_PROP_SOLID, FHU_PROP_SPIKES /* solid; who is thrown, pushed or knocked into it dies */, FHU_PROP_FIRE /* not solid; burns who stands in it */,
    FHU_PROP_WALL /* solid, and a wall on all sides: who is thrown against it is stunned, also where the object itself is open */,
    FHU_PROP_BREAKS /* version 13: solid, and it breaks when somebody stood on it for 12 seconds, all in all; ten seconds later it is there again (the ice of the game does it with its own cracks and sounds) */,
    FHU_PROP_USE /* version 14, not finished, off until props_usable(1): as on the maps, with the game's own buttons and moves: ballistas to shoot with, levers (alone, not on a LAN; an object that has nothing to use is solid, and so are traps that watch an area: geysers, explosive traps) */,
    FHU_PROP_DRAFT = 0x100 /* version 12, added to one of the others: see prop_draft */ };
typedef struct fhu_prop {
    int32_t prop;           /* its number */
    char name[64];          /* as in prop_name */
    float x, y, z, heading, size;
    int32_t solid, ready;   /* solid: enum fhu_prop_kind, as asked for; ready 0 = still loading */
} fhu_prop;
/* version 10: the camera (camera_get, camera_set) */
typedef struct fhu_camera {
    float x, y, z;
    float heading;          /* degrees, like player_info: 0 = +y, clockwise */
    float pitch;            /* degrees, up is positive, less than 90 */
    float fov;              /* degrees; camera_set: 0 = as the game has it */
} fhu_camera;
/* version 10: what a line hits (trace) */
typedef struct fhu_trace {
    int32_t hit;            /* 0 = nothing up to its end */
    int32_t prop;           /* the number of the object (prop_add) that was hit, 0 = a part of the map */
    float x, y, z;          /* where */
    float nx, ny, nz;       /* the side there looks this way: 0 0 1 = the ground */
    char name[80];          /* what was hit, also a part of the map: the game's name of that object, "" = it has none */
} fhu_trace;
/* version 10: the mouse on a screen (fhu_ui mouse) */
typedef struct fhu_mouse {
    float x, y;             /* on the stage: 0 .. 1920, 0 .. 1080 (more at the sides of a wide picture) */
    float dx, dy;           /* how far it moved since the last picture */
    float wheel;            /* turned up: 1, down: -1 */
    int32_t down;           /* held: 1 left, 2 right, 4 middle button */
    int32_t pressed;        /* pressed just now, the same numbers */
} fhu_mouse;
/* version 10: the parts of the game's own HUD (hud_show) and its texts (hud_text) */
enum fhu_hud_part {
    FHU_HUD_TOP = 1,        /* the bar at the top: portraits, scores, round, timer; also Dominion's zones */
    FHU_HUD_MAP,            /* the round map in the corner */
    FHU_HUD_FEATS,          /* the feats and the renown bar */
    FHU_HUD_CHAT,           /* Quick Chat */
    FHU_HUD_KILLS,          /* "Kill: +18 Renown" */
    FHU_HUD_FIGHTERS,       /* health bars, names and marks above the fighters */
    FHU_HUD_FIGHT,          /* the guard and the attack marks at you and your opponent */
    FHU_HUD_RETICLE         /* the dot to aim with */
};
enum fhu_hud_text { FHU_HUD_ROUND = 1 /* the line "ROUND 1/3" */, FHU_HUD_TIMER /* the timer under it */ };
typedef struct fhu_feat {                       /* FHU_EV_FEAT, player_feat */
    uint64_t id;            /* the game's feat id */
    char name[64];          /* as in the menus, in the game's language ("" = it has none) */
    int32_t slot;           /* 1-4, 0 = not one of the hero's four */
    float cooldown;         /* seconds */
    uint32_t text_id;       /* the name's text id */
    char target[48];        /* FHU_EV_FEAT: the fighter it was used on ("" = none: on himself, a place, his team ...) */
    int32_t target_team, target_kind;               /* kind as in fhu_pair, 0 = no target */
} fhu_feat;
enum fhu_pad_button { FHU_PAD_UP = 1, FHU_PAD_DOWN = 2, FHU_PAD_LEFT = 4, FHU_PAD_RIGHT = 8, FHU_PAD_START = 0x10, FHU_PAD_BACK = 0x20,
                      FHU_PAD_L3 = 0x40, FHU_PAD_R3 = 0x80, FHU_PAD_LB = 0x100, FHU_PAD_RB = 0x200, FHU_PAD_A = 0x1000, FHU_PAD_B = 0x2000,
                      FHU_PAD_X = 0x4000, FHU_PAD_Y = 0x8000, FHU_PAD_LT = 0x10000, FHU_PAD_RT = 0x20000 };
typedef struct fhu_pad {                        /* pad */
    uint32_t buttons;       /* FHU_PAD_* held now */
    float lx, ly, rx, ry;   /* the sticks, -1 to 1, up and right are above 0 */
} fhu_pad;
typedef struct fhu_player_info {                /* player_info: set size = sizeof(fhu_player_info) first */
    uint32_t size;
    int32_t alive;
    float x, y, z;          /* where he stands, in metres; z = up */
    float heading;          /* where he faces, 0-360 degrees */
    float rot[4];           /* the same as a quaternion x y z w */
    float health, max_health, stamina, max_stamina;
    int32_t kills, deaths;  /* this match: heroes killed, own deaths */
    int32_t soldier_kills, kill_streak;
} fhu_player_info;

/* version 11: FHU_EV_AREA */
typedef struct fhu_area {
    char who[48];   int32_t who_team, who_kind;     /* whose it is; kind as in fhu_pair */
    float x, y, z;          /* its middle */
    float radius;           /* metres: how far it hurts or works, 0 = not known */
    float delay;            /* seconds until it does: a bomb is thrown first */
    uint64_t id;            /* the game's id of that kind of area (the log names it: "an area ... of ...") */
} fhu_area;
/* version 11: a hero's voice lines (voice_lines) */
enum fhu_voice_kind { FHU_VOICE_OTHER, FHU_VOICE_TAUNT, FHU_VOICE_CHEER /* both: his combat emotes */, FHU_VOICE_EMOTE /* the other emotes */, FHU_VOICE_KILL /* what he shouts at an execution */, FHU_VOICE_FEAT,
                      FHU_VOICE_CRY /* version 12, voice_cries: at a special attack, in his own language */ };
typedef struct fhu_voice {
    uint32_t id;            /* for voice_play */
    int32_t kind;           /* FHU_VOICE_* */
    int32_t words;          /* 1 = he says or shouts something, 0 = only a sound (breath, effort, laughing) */
    char name[96];          /* the game's name of the sound */
} fhu_voice;
/* version 11: what input_block takes away, added up */
enum fhu_input { FHU_INPUT_MOVE = 1 /* walking, running, dodging, climbing, using things */, FHU_INPUT_FIGHT = 2 /* attacks, guard mode, guardbreak, parry, dodge, revenge */,
                 FHU_INPUT_FEATS = 4, FHU_INPUT_EMOTES = 8, FHU_INPUT_ALL = 15 };
/* version 11: feat_set */
enum fhu_feat_value { FHU_FEAT_COOLDOWN = 1 /* seconds */ };
/* version 11: an object of the map itself (map_object) */
typedef struct fhu_map_object {
    char name[64];          /* the game's name of it, with the number of the copy: GEN_PRO_K_Barrel_01A_003 */
    char object[64];        /* the name prop_add and disguise take, "" = it can't be placed */
    float x, y, z, heading; /* where it is */
    float min[3], max[3];   /* how big it looks, its own axes, from its place */
} fhu_map_object;

typedef struct fhu_player {
    char name[48];
    int team;               /* 1-4 */
    int is_bot;
    int is_local;           /* the player on this PC */
} fhu_player;

typedef struct fhu_modifier {
    uint64_t id;            /* the game's modifier id (what give_modifier takes) */
    const char *title;      /* e.g. "Bleed Attack" */
    const char *category;   /* "Offensive", "Defensive", "Buff", "Special" or "Drawback" */
    const char *desc;
} fhu_modifier;

/* ---- UI kit (inside a screen's draw callback only) -------------------------------------------
 * Coordinates are on the game's 1920x1080 menu stage (scaled and centred like its own menus).
 * Items that can be focused take part in one focus per screen, in drawing order: arrow keys move
 * it, the mouse takes it when it moves, Enter or a click activates. Hover/click sounds are played
 * for you. Everything looks like the game's own menus (its pictures and fonts). */
enum fhu_font { FHU_FONT_TITLE, FHU_FONT_LIST, FHU_FONT_LABEL, FHU_FONT_VALUE, FHU_FONT_DESC, FHU_FONT_SMALL };
enum fhu_key { FHU_KEY_ENTER, FHU_KEY_ESC, FHU_KEY_1, FHU_KEY_2, FHU_KEY_3, FHU_KEY_4, FHU_KEY_5, FHU_KEY_MOUSE,
               FHU_KEY_UP, FHU_KEY_DOWN, FHU_KEY_LEFT, FHU_KEY_RIGHT, /* version 8, for key() only: also the d-pad and left stick */
               FHU_KEY_SHIFT, FHU_KEY_CTRL, FHU_KEY_SPACE, FHU_KEY_DELETE, FHU_KEY_TAB /* version 10, for key() and key_down(). key() takes 'A' - 'Z' too now */ };

typedef struct fhu_legend { int key; const char *label; } fhu_legend;   /* key = enum fhu_key */

/* The layout of the game's Options pages (Esc > Options > Display), for rows made with option / choice /
 * toggle / slider / edit: rows FHU_OPT_W wide at x FHU_OPT_X, FHU_OPT_ROW apart from y FHU_OPT_Y (10 rows fit
 * above the footer), page_title() above them, tips() on the right of them. */
#define FHU_OPT_X   76.5f
#define FHU_OPT_Y   295.5f
#define FHU_OPT_W   1255.0f
#define FHU_OPT_ROW 53.0f
#define FHU_OBJ_X   60.0f       /* version 9: where the game shows its objectives */
#define FHU_OBJ_Y   230.0f

typedef struct fhu_ui {
    void (*begin)(float dim, int horizontal);   /* start the screen: dim 0-1 darkens the game behind,
                                                   horizontal = arrow keys go left/right (cards)   */
    void (*end)(void);
    void (*title)(const char *text, int centred);                       /* the page title (upper case) */
    void (*text)(float x, float y, int font, const char *text, float alpha, float wrap_w);
    float (*text_width)(int font, const char *text);
    int  (*list_item)(float x, float y, float w, const char *label);    /* 1 = activated (plays the click) */
    int  (*option)(float x, float y, float w, const char *label, const char *value, int arrows);
                                                /* a settings row; -1/+1 = value arrow used, else 0 */
    int  (*card)(float x, float y, float w, float h, uint64_t modifier_id, const char *title,
                 const char *subtitle, const char *desc, int drawback, int number);
                                                /* a modifier card with its icon; number 1-5 shows that
                                                   key (0 = none); 1 = activated (plays the click)   */
    int  (*footer)(const char *desc, const fhu_legend *right, int n);  /* clicked legend index or -1; {W} {SHIFT} {RMB} {WHEEL} ... in desc = the picture of that key (version 10) */
    int  (*focused)(void);                      /* index of the focused item (drawing order)        */
    int  (*key)(int key);                       /* 1 = that key was pressed this frame              */
    void (*close)(void);                        /* close the overlay                                */

    /* ---- version 5 (check api->version >= 5 before using these): the game's Options page pieces, the
     * same ones the in-game tool (fh_overlay) is made of. Rows are 48 high; see FHU_OPT_* for the layout. */
    int  (*choice)(float x, float y, float w, const char *label, const char *const *choices, int n, int *cur);
                                                /* a choice row: the value arrows, and for 2-20 choices the
                                                   game's choice boxes under the value (the mouse over a box
                                                   shows that choice, a click picks it); *cur = the index;
                                                   1 = *cur changed                                  */
    int  (*toggle)(float x, float y, float w, const char *label, int *on);
                                                /* the game's toggle box; 1 = *on flipped            */
    int  (*slider)(float x, float y, float w, const char *label, float *value, float lo, float hi, float step,
                   int decimals);               /* a number with the game's bar; arrows / keys step it;
                                                   1 = *value changed                                */
    int  (*edit)(float x, float y, float w, const char *label, char *buf, int buf_len, const char *empty_text);
                                                /* a text row: Enter (or a click) edits it in place, Enter
                                                   saves, Esc cancels; 1 = buf has the new text     */
    int  (*editing)(void);                      /* 1 = an edit row has the keys: leave Esc to it      */
    void (*heading)(float x, float y, const char *text);   /* a section heading (the game's list header) */
    void (*page_title)(const char *text);       /* the Options pages' title with the gold marker       */
    void (*tips)(const char *text);             /* the Options pages' TIPS box (right of the rows)     */
    int  (*list_begin)(int id, float x, float y, float w, float h, float row_h, int count, int focus_row,
                       int *first, int *last);  /* a scrolling list (the wheel scrolls it, the game's
                                                   scroll bar on its right): draw rows first..last at
                                                   list_row_y(i), call skip(1) for each other row (so the
                                                   keyboard focus stays right), then list_end(). id 0-15
                                                   keeps its scroll; focus_row = the row to keep in view
                                                   (-1 = none). One list at a time.                  */
    float (*list_row_y)(int i);
    void (*list_end)(void);
    void (*skip)(int n);                        /* n focusable items not drawn (rows scrolled away)   */

    /* ---- version 6 (check api->version >= 6 before using these): your own pictures. img = what
     * api->image_load gave. Nothing is drawn (and 0 returned) until the file is read; w or h 0 = from the
     * picture's shape. */
    int  (*image)(int img, float x, float y, float w, float h, float alpha);      /* 1 = drawn         */
    int  (*image_part)(int img, float x, float y, float w, float h, float u0, float v0, float u1, float v1,
                       uint32_t rgba);          /* a part of it (0-1 from the top left, e.g. one picture of
                                                   a sheet; u0 > u1 = mirrored), multiplied by a colour
                                                   0xRRGGBBAA (0xFFFFFFFF = as it is)                */
    int  (*image_button)(int img, float x, float y, float w, float h);
                                                /* the picture as an item: takes part in the focus, the
                                                   game's focus frame; 1 = activated (plays the click) */
    /* ---- version 7 ---- */
    void (*rect)(float x, float y, float w, float h, uint32_t rgba);   /* a filled box, colour 0xRRGGBBAA  */
    /* ---- version 8 ---- */
    int  (*text_button)(float x, float y, float w, float h, const char *label);
                                                /* a box with a text in its middle (one or two lines) as an item;
                                                   1 = activated (plays the click)                    */
    void (*set_focus)(int index);               /* the focus to the item with that index (drawing order), after begin */
    /* version 9: objectives drawn like the story's and arcade's (top left in the game: FHU_OBJ_X / FHU_OBJ_Y). HUD or screen */
    float (*objective)(float x, float y, float w, const char *text, int state);  /* one row: state 0 to do, 1 done, 2 failed;
                                                   returns its height (40)                                 */
    void (*objective_title)(float x, float y, const char *text);   /* the heading above them (upper case, 42 px) */
    int  (*tile)(float x, float y, float w, float h);   /* an empty item for your own rows: takes part in the focus, a dark band, the
                                                   game's focus frame; draw on it afterwards. 1 = activated (plays the click)  */
    int  (*icon)(uint64_t id, float x, float y, float size, float alpha);   /* the picture of a modifier or a feat, as on the cards;
                                                   1 = drawn. HUD or screen                                */
    int  (*to_screen)(float x, float y, float z, float *sx, float *sy);   /* where a place of the map (metres, like player_info) is in the
                                                   picture now. 1 = there; 0 = not in the picture: sx sy is the way to it, on
                                                   the edge; -1 = no camera (not in a match)               */
    int  (*marker)(float x, float y, float z, const char *text, uint32_t rgba);   /* a small diamond at that place with a text under it (NULL =
                                                   none); if it isn't in the picture, an arrow around the middle shows the way. Returns what to_screen does */
    int  (*key_down)(int key);                  /* 1 = held down now: enum fhu_key, or a letter 'A' - 'Z' */
    /* ---- version 10 ---- */
    void (*mouse)(fhu_mouse *out);              /* the mouse on a screen */
    void (*mouse_look)(void);                   /* call it in every picture in which the mouse turns something (the camera): the cursor stays where it is then, mouse() still tells dx and dy */
    int  (*ray)(float x, float y, float *from, float *dir);    /* the line from the camera through a place of the stage: from, and dir of length 1. With api->trace: what is under the mouse. 0 = no camera */
    int  (*line)(const float *a, const float *b, float thick, uint32_t rgba);   /* a line between two places of the map (x y z), as the camera sees them; 1 = drawn. Screen or HUD */
} fhu_ui;

typedef void (*fhu_screen_fn)(const fhu_ui *ui, void *user);

/* ---- the API ----------------------------------------------------------------------------------- */
/* version 9: one of the map's boosts */
enum fhu_boost_kind { FHU_BOOST_NONE, FHU_BOOST_HEALTH, FHU_BOOST_ATTACK, FHU_BOOST_BOUNTY, FHU_BOOST_SHIELD, FHU_BOOST_SPEED };
enum fhu_boost_status { FHU_BOOST_OFF, FHU_BOOST_READY, FHU_BOOST_TAKING, FHU_BOOST_TAKEN, FHU_BOOST_SOON };   /* SOON: before its first time */
typedef struct fhu_boost { int kind, status; float x, y, z; int take_ms, back_ms; int reserved[4]; } fhu_boost;

typedef struct fhu_api {
    uint32_t version;       /* FHU_API_VERSION of this build */
    uint32_t size;          /* sizeof(fhu_api) of this build */

    /* output */
    void (*log)(const char *fmt, ...);          /* to fh_console.log                               */
    void (*print)(const char *text);            /* to the game console                             */

    /* commands: name must start with "fh_"; shows in the console's autocomplete. args = the hint the
       console shows after the name, in < >, e.g. "on|off" (up to 27 characters; NULL = takes no arguments) */
    int  (*add_command)(const char *name, const char *help, const char *args, fhu_command_fn fn, void *user);

    /* events */
    int  (*on)(int type, fhu_event_fn fn, void *user);

    /* state */
    int  (*is_host)(void);                      /* 1 = this PC hosts (or plays alone)              */
    int  (*in_match)(void);                    /* 0 also while the menu pauses a match without other PCs */
    const char *(*local_name)(void);
    int  (*local_team)(void);                   /* 0 = not known yet (before the first spawn)     */
    int  (*players)(fhu_player *out, int max);  /* the heroes of this match (bots that left it: no more); returns the count */
    int  (*round_number)(void);                 /* the current/last round, 0 before round 1        */
    int  (*round_wins)(int team);               /* rounds that team won this match                 */
    int  (*rounds_to_win)(void);                /* from the match's ROUNDS TO WIN option (0 = n/a) */
    int  (*modifier_count)(void);               /* the arcade modifiers players can get            */
    int  (*modifier_get)(int i, fhu_modifier *out);
    int  (*modifier_find)(uint64_t id, fhu_modifier *out);

    /* actions (host-only ones return 0 on a client) */
    int  (*give_modifier)(const char *target, uint64_t id, int level, char *msg, int msg_len);
                                                /* target: a player name, "team1"-"team4", "all",
                                                   "players" or "bots"; level 1-3 (version 9: 0 = take it
                                                   away again, during a match). During a match it
                                                   applies 1 s later on every PC (same modifier again
                                                   replaces the old level). Host only.              */
    int  (*hold_round)(int hold);               /* at FHU_EV_ROUND_END: 1 = keep the winner standing,
                                                   0 = let the round end go on (1.5 s later). Host
                                                   only; every PC follows.                          */
    void (*ui_sound)(int which);                /* 0 = the menus' hover sound, 1 = their click, 2 =
                                                   their back (version 5; earlier builds play the click) */
    int  (*lan_send)(const char *channel, const void *data, int len);
                                                /* to the mod with the same channel on every other PC
                                                   (FHU_EV_LAN there); up to 600 bytes              */

    /* screens (the overlay) */
    int  (*add_screen)(const char *name, fhu_screen_fn draw, void *user);
    int  (*open_screen)(const char *name);
    void (*close_screen)(void);
    const char *(*screen)(void);                /* the open screen's name, "" = closed            */

    /* game modes (fh_gamemode <name>, set by the host, every PC gets it) */
    int  (*add_gamemode)(const char *name, const char *desc);
    const char *(*gamemode)(void);              /* "" = normal game */

    const char *mod_dir;                        /* the mod folder (FHUnchained), no trailing slash */

    /* ---- version 2: moves (check api->version >= 2). The same changes as OfflineTool's Moves tab and
       fh_move: ids are the game's move ids (hex in the movesets files), fields are the fh_move fields
       ("damage", "speed", "stamina_cost", "range", "length", "link0_start", ... see fh_move fields).
       Damage-type fields belong to the move's attack ability: every move using that ability changes.
       Changes are applied within a quarter second, stay until the game closes (never saved), sit on top
       of the movesets files, and are shared by all mods. LAN: the host's moves are used by every PC, so
       set/unset/anim return 0 on a PC that joined; during a LAN match changes wait for its end.      */
    int  (*move_find)(const char *hero, const char *move, uint64_t *id);
                                                /* hero: "Warden" or its key, move: "Attack_TH_Strike"
                                                   (names as in OfflineTool); 1 = found. Needs
                                                   movesets\movedb.json (comes with FHUnchained)      */
    const char *(*move_name)(uint64_t id);      /* "" = unknown                                     */
    const char *(*move_hero)(uint64_t id);      /* the hero that owns it, "" = shared or unknown     */
    int  (*move_set)(uint64_t id, const char *field, float value);    /* 1 = done                 */
    int  (*move_unset)(uint64_t id, const char *field);
                                                /* back to the files' / game's value; field NULL or
                                                   "" = every change a mod made to this move          */
    int  (*move_get)(uint64_t id, const char *field, float *value);
                                                /* the value in the game now (a loaded copy of the
                                                   move; 0 = not loaded). speed: the % in effect      */
    int  (*move_anim)(uint64_t id, uint64_t src_id);
                                                /* the move plays src's animation (src's hero not in
                                                   the match: his animations are loaded for it, during
                                                   a match); src_id 0 = its own again                  */
    void (*move_clear)(void);                   /* drop every change made by mods                     */
    int  (*move_default)(uint64_t id, const char *field, float *value);
                                                /* the game's own value, even while changed (scale from
                                                   this, not from move_get, to not stack changes)      */
    int  (*move_list)(const char *hero, int attacks_only, uint64_t *ids, int max);
                                                /* the hero's own moves (attacks_only: the ones with an
                                                   attack ability); returns the count, fills up to max */
    const char *(*hero_at)(int i);              /* hero names (0, 1, ...), NULL after the last one    */

    /* ---- version 3 (check api->version >= 3) */
    uint64_t (*player_move)(const char *name);  /* the move that player's hero is doing now (move id;
                                                   0 = unknown / not in a match). FHU_EV_MOVE tells
                                                   when it changes                                   */

    /* ---- version 4 (check api->version >= 4): added links, like OfflineTool's Moves tab (Feint box,
       "Add a link..."). A move gets a copy of another move's link: where it goes and the button check
       for it (e.g. a feint, a chain). Up to 8 per move and 256 in all (the movesets files' included).
       Same rules as version 2: on top of the files, shared by all mods, move_clear drops them, the host's
       are used on LAN (0 on a PC that joined), during a LAN match they wait for its end.               */
    int  (*move_link)(uint64_t id, uint64_t tmpl_id, int k, int start, int end);
                                                /* id gets a copy of tmpl's link k (k = index in
                                                   move_links(tmpl)); start/end = its window in frames
                                                   (30 per second), -1 -1 = the copied link's window cut
                                                   at id's end. 1 = done, 0 = bad values or full      */
    int  (*move_unlink)(uint64_t id, uint64_t tmpl_id, int k);
                                                /* remove that line; tmpl_id 0 = all a mod added to id */
    int  (*move_links)(uint64_t id, uint64_t *targets, int max);
                                                /* the loaded move's own links in the game's order: the
                                                   move each goes to (0 = not a move, e.g. a recovery
                                                   group). Returns the count (fills up to max), -1 = not
                                                   loaded (its hero is not in the game now)           */
    int  (*move_add_feint)(uint64_t id);        /* the attack gets the feint of its hero's move on the
                                                   same side (OfflineTool's Feint box rule). 1 = done,
                                                   0 = not loaded, not an attack, has a feint already,
                                                   or the list is full                               */
    int  (*move_add_feints)(const char *hero);  /* the same for every loaded attack of the hero; returns
                                                   how many got one (0 = hero not in the game now)    */

    /* ---- version 6 (check api->version >= 6) */
    int  (*move_replace)(uint64_t id, uint64_t src_id);
                                                /* wherever a hero would start move id, the fighter does the
                                                   whole other move (its movement, hit, reaction, timing,
                                                   recoveries and follow-ups), like OfflineTool's "The whole
                                                   move"; src_id 0 = its own again. Same rules as version 2;
                                                   at most 48 with the movesets files'. 1 = done       */
    int  (*image_load)(const char *file);       /* a picture from the mods folder: "yourmod/logo.png" (PNG,
                                                   JPG, BMP, GIF's first frame, TIFF; at most 4096 a side,
                                                   256 in all). Any thread, e.g. in fhu_mod_init; read in
                                                   the background, kept until the game closes. Returns its
                                                   number for image_size and fhu_ui (the same file = the
                                                   same number), 0 = refused. A file that can't be read is
                                                   named in fh_console.log                           */
    int  (*image_size)(int img, int *w, int *h);/* 1 = ready (*w, *h = its pixels), 0 = still being read,
                                                   -1 = failed                                       */
    /* ---- version 7 ---- */
    int  (*command)(const char *line);          /* runs one console line as if typed: Unchained's fh_
                                                   commands (fh_looks 1, fh_npcmoves guardian, ...),
                                                   other mods' commands and the game's own. Any thread;
                                                   it runs at the console's next update (a frame later),
                                                   its output goes to the console and fh_console.log.
                                                   1 = queued, 0 = refused (empty, over 500 characters,
                                                   or more than 64 lines waiting)                    */
    int  (*add_hud)(const char *name, fhu_screen_fn draw, void *user);
                                                /* something drawn on the game all the time, without
                                                   taking any input (scores, timers, names ...): draw
                                                   runs every frame on the render thread while no menu
                                                   of the overlay is open; in a match also not over the
                                                   game's own menus or the console. Only text, text_width,
                                                   image, image_part and rect draw there (no begin /
                                                   end, the rest do nothing). Same stage as screens
                                                   (1920 x 1080). The same name again replaces it;
                                                   draw NULL removes it. 1 = done                    */
    /* ---- version 8 ---- */
    int  (*player_info)(const char *name, fhu_player_info *out);
                                                /* a hero now: place, heading, health, stamina, kills. name =
                                                   as in players(); out->size = sizeof(*out) first. 1 = filled,
                                                   0 = not in the match. Any thread, also in a HUD    */
    int  (*player_feat)(const char *name, int slot, fhu_feat *out);
                                                /* the feat in slot 1-4 of a hero; 1 = filled. Main thread
                                                   (events, commands)                                */
    int  (*add_health)(const char *target, float amount);
                                                /* heal (or hurt, below 0) about 1 s from now, at the same
                                                   moment on every PC. target as in give_modifier. Host
                                                   only, during a match. Up to the hero's maximum; it never
                                                   kills (1 is left) and doesn't bring back the dead. 1 =
                                                   done, 0 = refused                                 */
    int  (*add_stamina)(const char *target, float amount);    /* the same for stamina             */
    int  (*play_emote)(int emote);              /* your own hero plays one of his emotes, FHU_EMOTE_*: the same as
                                                   its button, so every PC sees it. The game decides if it can
                                                   start now (the combat ones in guard mode). 1 = asked for,
                                                   0 = not in a match                                */
    int  (*emote_list)(const char *player, fhu_emote_info *out, int max);
                                                /* every emote of that player's hero (NULL = your own), about 70-160.
                                                   Returns the count, fills up to max. During a match, main
                                                   thread (events, commands)                         */
    int  (*play_emote_id)(uint64_t id);         /* your hero plays any of them, equipped or not: its animation is
                                                   loaded, it takes the place of your second emote of its kind
                                                   until it is over, and starts as soon as the game lets it
                                                   (alone at once, on LAN about 2 s later the first time, so
                                                   every PC has it). 1 = started, 0 = not now. Main thread */
    int  (*load_emote)(uint64_t id);            /* load it now, so that play_emote_id starts at once later (e.g. the ones
                                                   on your wheel at the match's start). The last 24 are kept. Main
                                                   thread; 1 = loading or loaded                      */
    int  (*fighting)(void);                     /* 1 = the player is in the fight right now: no game menu, no console.
                                                   For your own keys (GetAsyncKeyState)              */
    /* the game's own match events: it sends them to every PC and does them at the same moment (within 0.1 s; with friends on a LAN half a second later).
       Any hero, bots too, by his name. Host only, during a match, main thread. 1 = sent, 0 = refused */
    int  (*teleport)(const char *name, float x, float y, float z);   /* metres, as in player_info (a bot: about
                                                   1 s later)                                        */
    int  (*kill)(const char *name);             /* he dies, nobody gets the kill                      */
    int  (*set_health)(const char *name, float percent);     /* 0-100 of his maximum                  */
    int  (*set_stamina)(const char *name, float percent);
    int  (*set_timer)(int seconds);             /* the match (or round) timer                         */
    int  (*pad)(fhu_pad *out);                  /* the controller now, also while your screen is open (the game
                                                   doesn't see it then). 1 = there is one. Main thread */
    /* version 9: bots during a match. Host only, main thread. 1 = asked for, 0 = not now */
    int  (*bot_add)(int team);                  /* one more bot in that team (1-4). He loads and comes in a few seconds
                                                   later, like the game's own: FHU_EV_PLAYER_JOIN when he spawns. In
                                                   rounds modes he may wait for the next round. At most the game's bot
                                                   places (48, or 64 minus fh_humans) */
    int  (*bot_remove)(int team);               /* the newest bot bot_add put in that team leaves the match (his place
                                                   is not filled again). Bots of the mode itself stay */
    /* version 9: feats. Any feat of the game into any hero's slot during a match; every PC does it at the same moment */
    int  (*give_feat)(const char *name, uint64_t feat_id, int slot);  /* slot 1-4, 0 = the feat's own. Host only, main
                                                   thread. 1 = done, 0 = not now or the feat isn't loaded            */
    int  (*feat_get)(int i, fhu_feat *out);     /* the game's feats, i = 0, 1, ...: id, name, slot (its own 1-4),
                                                   cooldown. 1 = loaded in this match (can be given), 2 = not loaded
                                                   now (the story's own feats outside the story), 0 = past the last */
    int  (*feat_find)(const char *name, fhu_feat *out);   /* by the game's internal name (FEAT00026_DoomBanner) or the
                                                   name in the menus; 1 / 2 as feat_get, 0 = no such feat            */
    int  (*feat_text)(uint64_t feat_id, char *out, int len);   /* its description in the game's language; 1 = there
                                                   is one. ui->card shows a feat's own picture when given its id     */
    /* version 9: the round goes on although this team has won it (Elimination with every enemy down, the timer ...); the
       other team can still win. -1 = no team can win it. 0 = the game's own rule again (also at every new match). Host only; 1 = done            */
    int  (*keep_round)(int team);
    /* version 9: a fallen hero (player or bot) comes back in a second, also in a mode without respawns. Host only, main thread;
       1 = done, 0 = not fallen, nobody with that name or not the host                                                  */
    int  (*respawn)(const char *name);
    /* version 9: 1 = every feat is locked (as the HUD shows), kills don't unlock any; only a feat given with give_feat
       can be used, in any slot (then also the hero's own feat with the same f.slot number, if he still has it). Call it at FHU_EV_MATCH_START, before the heroes are in; 0 = the mode's own way
       again (also at every new match). For everyone, bots too. Host only; 1 = done                                     */
    int  (*lock_feats)(int on);
    /* version 9: what the fighters may do in this match, for everyone: 1 allowed, 0 forbidden, -1 as the mode has it (also at every new
       match). Names: "Feats" (also in modes without them), "Revive", "Feint", "Parry", "Dodge", "GuardBreak", "Throw", "Revenge", "Sprint", "Emote",
       "Deflect", "ZoneAttack", "LightAttack", "StrongAttack" ... (all 50: fh_rule). Host only; 1 = done                  */
    int  (*rule)(const char *name, int on);
    /* version 9: the map's boosts (the glowing zones of Elimination ...), in a match: fills up to max, returns how many there are  */
    int  (*boosts)(fhu_boost *out, int max);
    /* version 9: boost i (0 = the first of boosts()) goes there, a second later. Host only; 1 = done                  */
    int  (*boost_move)(int i, float x, float y, float z);
    /* version 9: 1 = everyone against everyone, whatever the teams: teammates can be locked on, hit and killed, bots attack them; 0 =
       teams again (also at every new match). The mode still thinks in teams: use keep_round(-1) until one is left. Host only */
    int  (*free_for_all)(int on);
    /* version 9: the map's start places (one for each start row), x y z each: fills up to max places, returns how many there are.
       In a match, main thread; for teleport and boost_move                                                           */
    int  (*start_places)(float *xyz, int max);
    /* version 9: like bot_add, but a certain character with his own look, name and way to fight: the arcade's bosses and guests. The name or a
       part of it ("Arcade_Boss_HoldenCross_Knight_Hybrid_Rank3", "Guardian_Viking"; fh_bots kinds lists all). He is loaded first, a few
       seconds; on a LAN he comes when every PC has him (after 45 s without that: a plain bot). 1 = asked for      */
    int  (*bot_add_as)(int team, const char *character);
    int  (*bot_kind)(int i, char *name, int len);   /* the characters, i = 0, 1, ...; 0 = past the last */
    /* version 9: a feat that is aimed at a place (Catapult, Arrow Storm ...) or thrown (Fire Flask, Javelin ...) and that give_feat put into slot 1-4 goes to x y z, as if he had
       aimed there; a bot can do it too. Needs lock_feats(1). Host only, in a match; 1 = sent, 0 = no such feat in that slot */
    int  (*place_feat)(const char *name, int slot, const float *xyz);
    /* version 9: a soldier or officer in any mode (they are not bots: no name, no portrait; FHU_EV_SOLDIER_DEATH when he falls). kind =
       "sergeant", "captain", "captain_guard", "archer" or "pikeman", in the look of the team's faction; xyz = where, NULL = a start place
       of the team. They fight whoever comes near them. Host only; 1 = he comes, 2-5 s later alone,
       12 s later when other PCs are in the match (each of them has to load him first)                                                  */
    int  (*soldier_add)(int team, const char *kind, const float *xyz);
    int  (*soldiers)(int team);                     /* how many of a team are alive, 0 = any team */
    int  (*soldiers_kill)(int team);                /* all of a team fall; how many */
    /* version 9: how often the feat in a hero's slot 1-4 can still be used: 0 = used up (the story's pickups: flasks, javelins ...)
       or nothing in that slot, -1 = no limit */
    int  (*feat_left)(const char *name, int slot);
    /* version 9: where the soldiers and officers of a team that are alive stand (x y z each, 0 = any team): fills up to max, returns how
       many there are. Any thread, every PC */
    int  (*soldier_list)(int team, float *xyz, int max);
    /* version 9: a text your mod keeps between sessions (save\mods.ini). mod = your mod's name, value up to 1000 characters on one line,
       NULL = remove it. save_get: 1 = there was one, 0 = no (out = "") */
    int  (*save_get)(const char *mod, const char *key, char *out, int len);
    int  (*save_set)(const char *mod, const char *key, const char *value);
    /* version 9: this bot leaves the match and a new one, any hero, comes into his place a few seconds later. The mode's own bots too. Making a hero
       takes a quarter of a second in which the picture stands still: best while nobody fights. Host only; 1 = he goes */
    int  (*bot_change)(const char *name);
    /* version 9: objects of the game's files (crates, trees, rocks, statues, walls, bridges, whole buildings) in the running match. name: from prop_name, exact or a part of it; heading in
       degrees like player_info, size 1 = as it is. solid 1 = fighters can't walk through it: its own collider at any size, or a box as big as the object when it has none (a tree: its trunk; grass, lights, smoke: never), 0 = only
       seen, 2 = spikes, 3 = fire, 4 = a wall on all sides (version 10, enum fhu_prop_kind). It is loaded first, a second or so. All are gone after the match. Host only, main thread; in a LAN match every PC gets it, solid once all have loaded it. Returns its
       number, 0 = no such object or not now */
    int  (*prop_add)(const char *name, const float *xyz, float heading, float size, int solid);
    int  (*prop_move)(int prop, const float *xyz, float heading, float size);    /* at once, can be done every frame; the solid part follows when it stands still */
    int  (*prop_remove)(int prop);                  /* 0 = all; how many */
    int  (*prop_get)(int i, fhu_prop *out);         /* the i-th one there (0, 1, ...); 0 = past the last */
    const char *(*prop_name)(int i);                /* every object there is, NULL after the last (about 14000) */
    int  (*props_save)(const char *file);           /* all of them into <mod folder>\maps\<file>.txt; how many, -1 = not possible */
    int  (*props_load)(const char *file);           /* puts the ones of such a file into the match; how many, -1 = no such file */
    /* ---- version 10 (2026-12-25) ---- */
    int  (*prop_bounds)(int prop, float *min, float *max);     /* how big it looks: x y z each, its own axes (heading 0, from its place), size counted in; 0 = not there yet */
    /* the camera of this PC, in a match. camera_set puts it anywhere until you give NULL (or the match ends): then the game's own is back. Call it as often as it shall move, once a frame;
       the hero stays where he is. Any thread; 0 = not now */
    int  (*camera_get)(fhu_camera *out);
    int  (*camera_set)(const fhu_camera *c);
    /* what a line from one place to another hits first: the ground, a wall, an object. The fight answers in its next step, so out is the answer to the last question, about 50 ms old: ask every frame.
       ignore = the number of an object it goes through (the one you are moving), 0 = none. Fighters are not hit. In a match, main thread; 1 = out is filled in, 0 = no answer yet */
    int  (*trace)(const float *from, const float *to, int ignore, fhu_trace *out);
    /* the game's own HUD, for this PC, until the match ends (each PC of a LAN match does it itself). Any thread; 0 = not possible */
    int  (*hud_show)(int part, int on);             /* 0 = this part goes away, 1 = it comes back (enum fhu_hud_part) */
    int  (*hud_text)(int which, const char *text);  /* your text in the bar at the top (enum fhu_hud_text), up to 63 characters, short ones fit; NULL or "" = the game's own again */
    int  (*hud_score)(int side, int value);         /* the number beside the crest: side 0 = yours, 1 = the other; -1 = the game's own again */
    int  (*hud_side)(const char *name, int side);   /* where a fighter's portrait is at the top: 0 = on your side, 1 = on the other, -1 = not at all, 2 = as the game has it */
    /* ---- version 11 (2026-12-26). In a match, main thread, host only, and every PC of a LAN match does it, where nothing else is said. 1 = done, 0 = not possible ---- */
    /* like rule, for one fighter: he may (1), may not (0), as always (-1). Also "Movement", "LockedOn" + "SnappedOn" + "AimedAt" (others can't aim at him), "Emote" ... until the match ends */
    int  (*fighter_rule)(const char *name, const char *rule, int on);
    int  (*hide_fighter)(const char *name, int on);          /* 1 = nobody sees him (body, armour, weapon); he is still there and can be hit. His name and health bar: hud_show */
    /* he looks like an object (a name prop_add takes; NULL = like himself again), size 1 = as big as it is. It goes where he goes and turns as he turns, and isn't solid; the rest is as with
       hide_fighter. Loaded first, a second or so. It stays when he falls: take it off then if you want to show him. Until the match ends */
    int  (*disguise)(const char *name, const char *object, float size);
    /* the game's own outline around a fighter (his disguise when he has one), or name NULL: around an object of prop_add, for ms milliseconds, 0 = off. rgba 0xRRGGBBAA. Only on this PC */
    int  (*outline)(const char *name, int prop, uint32_t rgba, int ms);
    int  (*voice_lines)(const char *name, fhu_voice *out, int max);     /* everything that hero says: returns how many, fills up to max. Every PC */
    int  (*voice_play)(const char *name, uint32_t id);       /* he says one of his lines now, who is near enough hears it. 0 = he has no such line, or he isn't here */
    int  (*input_block)(int what);                           /* this PC's player: these keys do nothing (enum fhu_input, added up), the camera still turns; 0 = all as always. Every PC for itself, until the match ends */
    int  (*end_round)(int team);                             /* the round is over and that team has won it, whatever the mode's rule says; also with keep_round */
    /* the map's own objects. map_objects: how many (-1 = still reading, a second or two: ask again; 0 = not in a match); map_object: the i-th. Every PC */
    int  (*map_objects)(void);
    int  (*map_object)(int i, fhu_map_object *out);
    /* a struct of yours (up to 600 bytes, no pointers in it) that is the same on every PC: call it once in fhu_mod_init with the same name everywhere. What the host writes into it comes to the others by itself
       (FHU_EV_SHARE there), also to who joins later. Only the host changes it, on the main thread. Any thread may read it */
    int  (*share)(const char *name, void *data, int len);
    int  (*after)(int ms, fhu_after_fn fn, void *user);      /* fn(user) once, ms milliseconds from now, on the main thread. Any PC, also outside a match; up to 64 wait at the same time */
    /* a value of a feat in this match, for everyone who has it (enum fhu_feat_value): its cooldown. The game's own again after the match */
    int  (*feat_set)(uint64_t feat_id, int what, float value);
    int  (*mute_fighter)(const char *name, int on);          /* 1 = nothing is heard of him: steps, armour, voice, weapon. Only what voice_play lets him say */
    int  (*max_health)(const char *name, float amount);      /* his greatest health, a second later; he keeps the same share of it (half stays half). Until he comes back or the next round */
    int  (*jump)(const char *name, const float *speed);      /* he jumps, 1.2 m high, a second long. speed: x y in m/s, NULL = straight up. 0 = he is up already, or fallen */
    /* ---- version 12 ---- */
    /* the lines of all heroes: what they shout in their own language at their special attacks (Centurion, Lawbringer, Warden ... Latin, the Vikings, the Samurai ...), 1 to 5 seconds. voice_play lets any fighter say
       them, whoever he is; the sound is loaded for it, so it can come a moment later. Returns how many, fills up to max. Any thread */
    int  (*voice_cries)(fhu_voice *out, int max);
    /* an object that is being placed. prop_add with solid | FHU_PROP_DRAFT, or prop_draft(prop, 1) for one that is there: from then on what happens to it is only seen on this PC, and it isn't solid where it is moved to.
       prop_draft(prop, 0): done, all PCs of the match get it as it is now, solid from one step of the fight on. 0 = not possible: a ladder that is there already, on a LAN (add another one as a draft and
       remove the old one when it is put down). The others see and feel an object that was there at its old place until then. Host, main thread */
    int  (*prop_draft)(int prop, int on);
    /* ---- version 13 ---- */
    /* how an object leans, in degrees, on top of its heading: pitch = its front goes up (90 = it lies on its back), then roll = it leans to its right (90 = it lies on its right side). Like prop_move: at once, can be done
       every frame, and the solid part follows when it stands still. Its place stays where it is, it turns around that. prop_bounds stays the box in its own axes, as if it stood upright. 0 = no such object, or a ladder: they stay
       upright. Host, main thread */
    int  (*prop_tilt)(int prop, float pitch, float roll);
    int  (*prop_tilted)(int prop, float *pitch, float *roll);
    /* ---- version 14 ---- */
    /* what a placed lever (GP_INT_Lever as FHU_PROP_USE) moves when somebody pulls it: a pit cover of the game (GP_INT_PitCover) that is there as FHU_PROP_USE opens, any other object is a gate, it goes up by its own height and with the next pull
       down again. 0 = the nearest of these traps within 40 m, or the nearest object with Gate, Door or Portcullis in its name; that is what it does without prop_link. 0 = no such lever or object. Each pull is an FHU_EV_LEVER.
       Host, main thread */
    int  (*prop_link)(int lever, int target);
    /* the switch for FHU_PROP_USE (offline.ini [props] usable, fh_prop usable): 1 / 0 = switch it for the objects that come from now on and remember it, -1 = only ask. Returns how it is now. 0 (that is how it starts): they are only solid */
    int  (*props_usable)(int on);
} fhu_api;

/* what a mod exports */
typedef int (*fhu_mod_init_fn)(const fhu_api *api);

#ifdef __cplusplus
}
#endif
#endif

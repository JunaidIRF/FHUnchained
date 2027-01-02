r"""commands_md.py: writes docs/COMMANDS.md, the list of all console commands and of everybody fh_bots can bring. Names, arguments and descriptions of the normal
commands, the mods' commands, the characters, soldiers and rules come out of the source; the developer commands are described here (tests/unit/test_docs.py
complains about one that is missing). Run it after a command changed: python research/generators/commands_md.py"""
import glob, os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from commands_text import FORMS, HIDDEN, WORDS
R = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
def rd(*p): return open(os.path.join(R, *p), encoding='utf-8', errors='replace').read()
SRC = {os.path.relpath(f, R): open(f, encoding='utf-8', errors='replace').read() for e in ('c', 'cpp') for f in glob.glob(os.path.join(R, 'src', '**', '*.' + e), recursive=True)}
V, CORE = rd('src', 'version_proxy.c'), rd('src', 'fhu_core.inc.c')
MODS = ('survival', 'prophunt', 'lastman', 'cardduel', 'mapedit', 'emotewheel')      # in the players' package
MODE_NOTE = {'fh_survival': 'survival', 'fh_prophunt': 'prophunt', 'fh_lastman': 'lastman', 'fh_cardduel': 'cardduel'}
# developer commands: arguments, what for. Grouped
DEV = [('In a match (the host; what a mod does, by hand)', [
  ('fh_boosts', '`<number> me` / `<number> <x> <y> <z>`', 'the map\'s boosts (attack, shield, health, speed); moves one'),
  ('fh_fighter', '`rule <who> <rule> 1 \\| 0 \\| -1` / `hide <who> 1` / `look <who> <object> [size]` / `voices <who> [play <n> \\| cry <n>]`', 'one fighter: his rules, unseen, disguised as an object, his voice lines'),
  ('fh_fighter', '`line <who> <rrggbbaa> [ms]` / `mute <who> 1 \\| 0` / `health <who> <most>` / `jump <who> <x> <y>` / `kill <who>` / `win <team>`', 'an outline, no sounds from him, his full health, a jump, his fall, the end of the round'),
  ('fh_fighter', '`objects [part]` / `at <who>` / `block <mask>` / `press <mask> <ms>`', 'the map\'s own objects (into the log), where his object is, keys taken away, keys nobody pressed'),
  ('fh_feat', '`<who> <feat> [slot 1-4]` / `list [text]` / `slots` / `lock 1 \\| 0` / `allow 1 \\| 0` / `place <who> <slot> <at whom>`', 'gives any feat of the game; only given feats work (`lock`); feats in every mode (`allow`)'),
  ('fh_move', '`link <move> <from move> <n> [start end]` / `unlink <move>` / `links <move>` / `linkwatch`', 'copies of other moves\' links (where a move can go on); the other words of `fh_move` are under [Every form](#every-form)'),
  ('fh_ffa', '`1` / `0`', 'everyone against everyone in this match'),
  ('fh_keepround', '`<team>` / `-1` / `0`', 'that team (-1 = nobody) can\'t win the round; 0 = normal'),
  ('fh_timer', '`<seconds>`', 'the round\'s time'),
  ('fh_respawn', '`<who>`', 'a fallen hero comes back'),
  ('fh_rule', '`<name> 1 \\| 0 \\| -1`', 'a rule of the mode for this match, -1 = as the mode has it. The names are below'),
  ('fh_hud', '`round <text>` / `timer <text>` / `score <0 \\| 1> <n>` / `side <0 \\| 1 \\| -1 \\| 2> <name>` / `hide \\| show <1-8>` / `reset`', 'texts and parts of the game\'s HUD'),
  ('fh_camera', '`<x> <y> <z> <heading> <pitch> [fov]` / `0`', 'the camera somewhere else'),
 ]), ('Starting matches without the menus', [
  ('fh_match', '`<mode> [map number]` / `list [text]` / `hero <id>` / `0`', 'the next Hero Tactics is another mode; start it with `fh_flow HeroTactics`'),
  ('fh_flow', '`<message>` / `list [text]`', 'posts one of the game\'s own menu messages'),
  ('fh_autostart', '', 'the "press start" screen goes on by itself, once'),
  ('fh_worlds', '', 'writes the maps behind the dev Create Match menu to the log'),
 ]), ('LAN tests', [
  ('fh_lan', '`join [seconds]` / `team` / `pick <team>` / `leave`', 'joins the match on the LAN, chooses a team, leaves'),
  ('fh_lan', '`report 1 \\| 0`', 'when two PCs differ, the game writes what was in that step (`fh_snap_<ms>.xml`)'),
  ('fh_lan', '`lag <ms> [more]` / `0`', 'what this PC sends leaves that much later, as over a slow Wi-Fi. Off unless you type it'),
  ('fh_lan', '`slow <seconds>` / `runs 1 \\| 0` / `keep 1 \\| 0` / `trace 1 \\| 0`', 'this PC loads characters slowly; order of the simulation\'s steps into `fh_runs.txt`; without keep.c; packets of the match search into the log'),
 ]), ('Input for tests', [
  ('fh_pad', '`<x> <y> [buttons hex] [ms] [lt] [rt] [rx ry]`', 'a controller made up by the DLL: sticks -100 to 100, triggers 0 to 255'),
  ('fh_input', '`light \\| heavy \\| zone <l \\| r \\| t> [ticks]`, `feint`, `dodge`, `guardbreak`, `walk <deg>`, `wait <ticks>`, `lock 1 \\| 0`, `guard <l \\| r \\| t \\| 0>`, `0`', 'moves of your own hero, step by step. Only on this PC: not in LAN matches'),
  ('fh_input', '`parry 1 \\| 3 \\| 0` / `feat <1-4>`', 'with `lock 1`: parries the locked enemy\'s attacks by itself, 3 = only holds the guard on the right side; uses a feat'),
  ('fh_uikey', '`<key> [ms]`', 'a key or the mouse for the Unchained windows only'),
  ('fh_shot', '`[path]`', 'saves the next frame as a .bmp'),
 ]), ('Looking inside', [
  ('fh_fxlog', '`1 \\| 2 \\| 0`', 'effects and sounds go to `fh_fx.txt`; 2 = also a picture of every parry'),
  ('fh_prop', '`probe [<n> \\| grid \\| side \\| step \\| line \\| walls <text>]`', 'what the fight\'s checks of the ground and the walls hit, into the log'),
  ('fh_profile', '`[seconds] [ms]`', 'measures what costs time, into `fh_profile.txt`; with `ms` only in frames that took longer than that'),
  ('fh_matchwatch', '`1 \\| 0`', 'who changes the phase of the match, into the log'),
  ('fh_revengetest', '`[ms]`', 'the guard against the game\'s big match crash: how often it was needed'),
  ('fh_clothfix', '`1 \\| 0 \\| check`', 'the faster cloth physics (`fast_cloth` in offline.ini)'),
  ('fh_hwwatch', '`<address hex> [1 \\| 2 \\| 4 \\| 8] [w \\| rw]` / `status` / `0`', 'who writes to this address'),
  ('fh_loadset', '`<id hex>` / `list` / `release`', 'loads an object of the game\'s data. A wrong id can crash the game'),
  ('fh_rootset', '`<id hex>` / `reset`', 'your hero gets this moveset (load it with fh_loadset first)'),
 ])]
BANG = [('!ping', 'is the DLL there'), ('!cmds [text]', 'the game\'s own console commands'), ('!flow', 'the menu\'s state machines'), ('!msg <address>', 'posts a menu message'), ('!menu [name]', 'the menu asked for'), ('!charsel', 'takes the last hero in the hero choice, once'),
  ('!divs, !divnames', 'maps and modes of the custom match list'), ('!enc <id>, !encdump, !encmap', 'arcade quests and their chapters'), ('!loctext <first> <last>', 'the game\'s texts'), ('!objtext <vtable>', 'objects of a class with their texts'), ('!defaultlooks', 'the heroes\' normal gear'),
  ('!bz, !bzread <file>, !inv', 'store data and inventory'), ('!chatsys, !chatset, !chatwatch, !chattest, !chatmode, !chatline', 'the chat window'), ('!di, !kb, !pad, !kq, !src', 'keyboard, mouse and controller state'), ('!ilock, !iunlock <n>, !layers, !layeron <n>', 'what blocks input'),
  ('!read <address> <length>, !q <address> [count], !refs <address> [count], !scan <address>, !findobj <vtable>, !findtext <word>', 'looks into the game\'s memory'), ('!hwbp <address>, !vtrace <vtable>', 'who uses an address, who calls a class'),
  ('!write <address> <bytes>, !patch <address> <bytes>, !call <address> [arguments]', 'changes the game\'s memory or runs its code: a mistake crashes it')]
def show(c, form): return '`%s`' % cell((c + ' ' + form).strip())
SMALL = {'on', 'of', 'to', 'the', 'as', 'at', 'over', 'after', 'if', 'for', 'by', 'and', 'in', 'vs'}
def feats():                                       # (group, hero, the game's name, readable), sorted. The hero codes and heroes: heroanim_table.h
    hero = dict(re.findall(r'(H0\d\d)\w*", 0x\w+, 0x\w+ \},\s*/\* ([^:*]+):', rd('src', 'moves', 'heroanim_table.h')))
    has = re.findall(r'\{ "([^"]+)", 0x\w+, \{ ([^}]*) \}, \{', re.search(r'g_ft_anims\[\] = \{(.*?)\n\};', rd('src', 'features', 'feat_anims.h'), re.S)[1])      # the older codes: the hero who has the moves of most of these feats
    for c, l in {c: set(re.findall(c + r'_FEAT0*(\d+)', rd('src', 'features', 'feat_table.h'))) for c in ('H019', 'H020', 'H021', 'H022')}.items():
        if c not in hero: hero[c] = max((h for h, _ in has if h not in hero.values()), key=lambda h: len(l & set(dict(has)[h].split(', '))))
    out = []
    for n in re.findall(r'\{ "([^"]*)", 0x', rd('src', 'features', 'feat_table.h')):
        t, g, h = n, 'The heroes\'', ''
        m = re.match(r'(H0\d\d)_', n)
        if m: h = hero.get(m[1], '')
        if n.startswith('DEP') or 'CUT_USE' in n: g = 'Old ones, not used by the game any more'
        elif n.startswith('Campaign_') or n.startswith('GeVk'): g = 'The story\'s'
        elif n.startswith('FEATEVENT') or n.startswith('Expansion_'): g = 'Events and guardians'
        t = re.sub(r'^(DEPRECATED-|DEP[-_])', '', t); t = re.sub(r'^H0\d\d_', '', t); t = re.sub(r'^(KAF_|GeVk\d+_|GeTk\d+_|UnKtTk\d+_|UnSaHy\d+_|Expansion_TSGM_)', '', t); t = re.sub(r'^FEAT(EVENT)?\d+_', '', t)
        t = re.sub(r'^Campaign_(Feat_?Pickup_|Feat_|PROTO_)?', '', t); t = re.sub(r'^(S\d+TU\d|GMES\d+TU\d)_', '', t); t = re.sub(r'_CUT_USE_.*', '', t)
        kind = 'passive' if re.search(r'(^|_)Passive_', t) else ''; t = re.sub(r'(^|_)(Active|Passive|AutoCast|SelfCast|FightMove|Alt|Knight_Champion)(?=_)', '', t)
        w = [WORDS.get(x, x) for p in re.split(r'[_ ]+', t) if p for x in ([p] if p in WORDS else re.findall(r'AoE|AOE|DMG|ATK|CC|GB|XP|HP|DbD|[A-Z]+(?=[A-Z][a-z])|[A-Z]?[a-z]+|[A-Z]+|\d+v\d+|\d+', p))]
        t = ' '.join(x for x in w if x); t = re.sub(r'\b[Ll]vl (\d)', r'level \1', t); t = re.sub(r'\bS (\d+)', r'season \1', t)
        t = ' '.join(x.lower() if k and x.lower() in SMALL else x[:1].upper() + x[1:] for k, x in enumerate(t.split()))
        out.append((g, h, n, t, kind))
    return out
def words_of(src, fn):                             # the words a command's function asks for
    b = [m[0] for s in src for m in re.finditer(r'static void (?:FHU_CALL )?%s\((?:void \*console, )?const char \*\w+(?:, void \*\w+)?\) *\{.*?\n\}\n' % fn, s, re.S)]
    return {a for x in b for a in re.findall(r'(?:_str[n]?icmp|strcmp)\((?:\w+|w\[0\]), "(\w[\w ]*)"', x)}
def table():
    args = {m[1]: re.findall(r'\{ 0, "([^"]*)" \}', m[2]) or re.findall(r'"([^"]*)"', m[2]) for m in re.finditer(r'struct fh_arg (fh_arg_\w+)(?:\[\])? = (\{.*?\});\n', V, re.S)}
    out = {}
    for m in re.finditer(r'\{ fh_vtable, \{ 0, 0 \}, "(fh_\w+)",\s*"((?:[^"\\]|\\.)*)", (?:&?(fh_arg_\w+)|NULL)', V): a = args.get(m[3], []); out[m[1]] = (' '.join('<%s>' % x for x in a), m[2].replace('\\"', '"'))
    return out
def bots():
    n = re.findall(r'\{ "([^"]+)", 0x', rd('src', 'features', 'bot_table.h')); d = {}
    def put(g, name): d.setdefault(g, []).append(name)
    for x in n: put('bosses' if x.startswith('Arcade_Boss_') else 'guardians' if 'Guardian' in x else 'guests', x)
    return d
def doc_lines(o): return '\n'.join(o).split('\n')
def cell(s): return s.replace('|', '\\|')
def text(s): return cell(s).replace('<', '&lt;')      # (GitHub takes <team> for HTML)
def main():
    T, B = table(), bots()
    pages = re.findall(r'"(Match|Fight|Heroes|Modes|Sound|Other) +([^"]+)"', CORE[CORE.index('static void help_command'):])
    diag = [c for c in T if T[c][1].startswith('(diagnostic)')]
    o = ['# Console commands', '', 'Open the console with the ` key (left of 1). `fh_help` lists the commands, `fh_help <command>` explains one, and a command alone shows its value.',
         '',
         'How it is written here:', '', '| | |', '|---|---|', '| `<name>` | your own word or number there, without the `< >` |', '| `[size]` | can be left out |', '| `1\\|0` | one of these |', '| `add`, `list` | exactly this word |', '', '*Made by `research/generators/commands_md.py` from the source.*', '', '**On this page:** [Commands](#commands) · [Every form](#every-form) · [In detail](#in-detail) · [Game modes and mods](#game-modes-and-mods) · [Bots: who can come](#bots-who-can-come) · [Developer commands](#developer-commands) · [Rules](#rules-for-fh_rule-and-fh_fighter) · [Feats](#feats-for-fh_feat) · [Commands by file](#commands-by-file)'.replace(' · ', ', '), '', '## Commands', '']
    seen = set()
    for g, l in pages:
        o += ['### ' + g, '', '| Command | What follows | What it does |', '|---|---|---|']
        for c in l.split():
            if c in T and c not in seen: seen.add(c); o.append('| `%s` | %s | %s |' % (c, '`%s`' % cell(T[c][0]) if T[c][0] else '', text(T[c][1])))
        o.append('')
    rest = [c for c in T if c not in seen and c not in diag]
    if rest: o += ['### More', '', '| Command | What follows | What it does |', '|---|---|---|'] + ['| `%s` | %s | %s |' % (c, '`%s`' % cell(T[c][0]) if T[c][0] else '', text(T[c][1])) for c in rest] + ['']
    o += ['## Every form', '', 'The commands above that can be written in more than one way, and the ones of the mods.', '', '| Write | What it does |', '|---|---|'] + ['| %s | %s |' % (show(c, f), text(w)) for c, f, w in FORMS] + ['']
    o += rd('research', 'generators', 'commands_details.md').replace('\r\n', '\n').strip('\n').split('\n') + ['']
    o += ['## Game modes and mods', '', 'These come from the mods in `FHUnchained\\mods` that belong to the package. A mode: `fh_gamemode <name>` on the host, then the next match; `fh_gamemode 0` = normal again.', '', '| Command | What follows | What it does |', '|---|---|---|']
    ex = []
    for f in sorted(glob.glob(os.path.join(R, 'examples', '*', '*.c'))):
        mod = os.path.basename(f)[:-2]
        for m in re.finditer(r'add_command\(\s*"(\w+)",\s*"((?:[^"\\]|\\.|"\s*")*)",\s*("(?:[^"\\]|\\.)*"|NULL)', open(f, encoding='utf-8').read()):
            a = '' if m[3] == 'NULL' else m[3].strip('"'); line = '| `%s` | %s | %s |' % (m[1], '`<%s>`' % cell(a) if a else '', text(re.sub(r'"\s*"', '', m[2]).replace('(example mod) ', '')))
            (ex if mod not in MODS else o).append(line)
    o += ['', 'Only in the modding kit, as examples with source (`FHUnchained\\sdk\\examples`):', '', '| Command | What follows | What it does |', '|---|---|---|'] + ex + ['']
    o += ['## Bots: who can come', '', 'In a running match, on the host. Everybody in a LAN match sees them.', '', '| Command | What it does |', '|---|---|',
          '| `fh_bots add 2` / `fh_bots add 2 3` | one random bot / three of them for team 2 |', '| `fh_bots add 2 Arcade_Guardian_Knight` | a certain character for team 2. A part of the name is enough: `fh_bots add 2 Ragnar` (the first one that has it) |',
          '| `fh_bots remove 2` / `fh_bots remove 2 3` | the newest one / three added with `add` leave team 2 |', '| `fh_bots change <name>` | that bot leaves, another random one comes |', '| `fh_bots kinds [text]` | the names below, in the game |',
          '| `fh_bots soldier 2 captain` | a soldier 4 m in front of you, see below; `count` = how many are there, `kill` = all of the team fall |', '| `fh_bots` | how many were added |', '',
          'He comes after a few seconds, because he has to be loaded first; on a LAN when every PC has him. In Elimination `fh_keepround -1` keeps the round going meanwhile (`fh_keepround 0` = normal).', '', '### Bosses of the arcade', '', 'Rank 1 is the weakest, 3 the strongest.', '', '| Boss | Faction and kind | Names |', '|---|---|---|']
    fam = {}
    for x in B['bosses']:
        m = re.match(r'Arcade_Boss_(\w+?)_(Knight|Viking|Samurai)_(\w+)_Rank(\d)', x); fam.setdefault((m[1], m[2] + ', ' + m[3]), []).append(x)
    nice = {'HoldenCross': 'Holden Cross', 'IoriArmor': 'Iori, in armour', 'IoriNaked': 'Iori, without armour'}
    for (n, k), l in fam.items(): o.append('| %s | %s | %s |' % (nice.get(n, n), k, '<br>'.join('`%s`' % x for x in l)))
    o += ['', '### Guardians', ''] + ['- `%s`' % x for x in B['guardians']] + ['', '### Guests, event and story characters', ''] + ['- `%s`' % x for x in B['guests']]
    kinds = re.findall(r'\{ "(\w+)", 0x[0-9a-f]+u?ll, ', re.search(r'g_sim_kinds\[\] = \{(.*?)\};', rd('src', 'features', 'botspawn.c'), re.S)[1])
    o += ['', '### Soldiers', '', 'For `fh_bots soldier <team> <kind>`: ' + ', '.join('`%s`' % k for k in kinds), '', '## Developer commands', '',
          'Hidden: they work, but `fh_help` and the suggestions don\'t show them. They are for making mods and for tests, last until the game closes at most, and can confuse a match or crash the game. Each alone usually shows how it is used.', '']
    for g, l in DEV: o += ['### ' + g, '', '| Command | What follows | What it does |', '|---|---|---|'] + ['| `%s` | %s | %s |' % (x[0], x[1].replace(' \\| ', '\\|'), x[2]) for x in l] + ['']
    o += ['### Hidden words of other commands', '', '| Write | What it does |', '|---|---|'] + ['| %s | %s |' % (show(c, f), text(w)) for c, f, w in HIDDEN] + ['']
    o += ['### Diagnostic', '', '| Command | What follows | What it does |', '|---|---|---|'] + ['| `%s` | %s | %s |' % (c, '`%s`' % cell(T[c][0]) if T[c][0] else '', text(T[c][1].replace('(diagnostic) ', ''))) for c in diag] + ['']
    rules = re.findall(r'"(\w+)"', re.search(r'g_rule_names\[\] = \{(.*?)\};', rd('src', 'features', 'rules.c'), re.S)[1])
    o += ['## Rules for fh_rule and fh_fighter', '', '`fh_rule <name> 0` switches one off for the whole match, `fh_fighter rule <who> <name> 0` for one fighter; 1 = on, -1 = as the mode has it.', '', ', '.join('`%s`' % r for r in rules), '',
          '## Feats for fh_feat', '', '`fh_feat <who> <feat> [slot 1-4]` gives a feat to a hero in a match you host, e.g. `fh_feat me FEAT00026_DoomBanner 4`. Write the name in the first column exactly like that (the game has some with a space or a spelling mistake in them). The name from the game\'s menus works too, in the game\'s language: `fh_feat list <text>` shows both. The last column is only the first one in plain words.', '',
          'Any feat works on any hero, in a mode that has feats; `fh_feat allow 1` allows them in every mode, `fh_feat lock 1` leaves only the given ones.', '']
    F = feats()
    for g in dict.fromkeys(['The heroes\'', 'Events and guardians', 'The story\'s', 'Old ones, not used by the game any more']):
        o += ['### ' + {'The heroes\'': 'Hero feats', 'The story\'s': 'Story feats'}.get(g, g), '', '| Feat | %s | In words |' % ('Hero' if g.startswith('The heroes') else 'Kind'), '|---|---|---|'] + ['| `%s` | %s | %s |' % (n, h if g.startswith('The heroes') else k, t + (' (passive)' if k and g.startswith('The heroes') else '')) for gg, h, n, t, k in F if gg == g] + ['']
    o += ['## Commands by file', '', 'Commands can also be written into `fh_cmd.txt` in the game folder, one per line: the game runs them as if they were typed, and the answers are in `fh_console.log`. The tests in `tests/live` work this way. Every `fh_` command works, and these, which only exist there:', '', '| Command | What it does |', '|---|---|'] + ['| %s | %s |' % (', '.join('`%s`' % c for c in x.split(', ')), y) for x, y in BANG] + ['']
    if 'check' in sys.argv:                        # test_docs.py: is the file the one the source gives?
        if rd('docs', 'COMMANDS.md').replace('\r\n', '\n') != '\n'.join(o): print('docs/COMMANDS.md is old: python research/generators/commands_md.py'); return 1
    else: open(os.path.join(R, 'docs', 'COMMANDS.md'), 'w', encoding='utf-8', newline='\n').write('\n'.join(o))
    seen_in = {c: ' '.join(l for l in doc_lines(o) if re.match(r'\| `%s\b' % c, l)) for c in set(re.findall(r'`(fh_\w+)', '\n'.join(o)))}      # a word of the source that no line of its command has
    same = {'on', 'off', '2', 'OpenGameMenu'}      # other ways to say 1 and 0; a message, not a word
    sub = sorted('%s %s' % (c, x) for c, f in re.findall(r'fh_word\(line, "(fh_\w+)"\)\)\) \{[^\n]*\n\s+(?:static[^\n]*\n\s+)?(\w+_command)\(console, a\)', V) for x in words_of(SRC.values(), f) if not re.search(r'\b%s\b' % re.escape(x), seen_in.get(c, '')) and x not in same)
    for f in glob.glob(os.path.join(R, 'examples', '*', '*.c')):
        s = open(f, encoding='utf-8').read()
        for c, fn in re.findall(r'add_command\(\s*"(\w+)",.*?, (\w+), NULL\);', s): sub += ['%s %s' % (c, x) for x in words_of([s], fn) if not re.search(r'\b%s\b' % re.escape(x.strip()), seen_in.get(c, '')) and x not in same]
    words = {m for s in SRC.values() for m in re.findall(r'fh_word\(line, "(fh_\w+)"\)', s)}; doc = '\n'.join(o)
    miss = sorted(w for w in words if '`%s`' % w not in doc); bm = sorted(w for w in {m for m in re.findall(r'cmd, "(![a-z]+)', V)} if w not in doc)
    print('docs/COMMANDS.md: %d commands, %d mod commands, %d characters, %d rules; missing: %s %s' % (len(T), doc.count('`fh_') and len(ex), sum(map(len, B.values())), len(rules), miss + sub, bm)); return 1 if miss or bm or sub else 0
if __name__ == '__main__': sys.exit(main())

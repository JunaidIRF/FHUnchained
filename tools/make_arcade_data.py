"""Writes data/arcade_builder_data.js (the lists of the arcade editors in OfflineTool and the game) from the files in
paths.GAME_FILES\analysis (catalog dump, encounter shapes/ids, map table + names, bots, modifiers: written by
the mod's developer commands in a running game). Run it again if those change."""
import json, os, re

import paths


def A(*p):
    return os.path.join(paths.GAME_FILES, 'analysis', *p)


cat = json.load(open(A('catalog.json.dat'), encoding='utf-8'))

# Encounters: catalog definitionId -> object (encmap.txt) -> shape (encounters.txt).
shape = {}
for line in open(A('encounters.txt'), encoding='utf-8'):
    head, bots, player = line.rstrip('\n').split('|')
    oid, name = head.split(None, 1)
    slots = [len(b.strip('[]').split(',')) if b.strip('[] ') else 0 for b in re.findall(r'\[[^]]*\]', bots)]
    shape[int(oid)] = (name.strip(), slots, len(player.split()))
fighters = {}                                                # enc_fighters.txt: research/game_files/arcade_fighters.py
for line in open(A('enc_fighters.txt')):
    f = [int(x) for x in line.split()]
    fighters[f[0]] = f[1:]
encounters = []
for line in open(A('encmap.txt'), encoding='utf-8'):
    f = line.split()
    if len(f) < 3 or int(f[1]) not in shape:
        continue
    name, bots, player = shape[int(f[1])]
    m = re.match(r'(?:LEGACY_)?EncounterData_(?:AID(\d+)_(\d+)_(.+?)_(Easy|Medium|Hard)'
                 r'|Weekly_(?:\d+_)?(.+?)_0?(\d+))$', name)
    diff = ''
    if m and m.group(1):
        group = m.group(3).replace('AOE Storm', 'AOEStorm').strip('_')
        group = {'Boosts': 'Boost', 'FiringSqurd': 'FiringSquad'}.get(group, group)
        diff = m.group(4)
        label = 'Quest %s ch.%s %s' % (m.group(1), m.group(2), diff)
    elif m:
        group, label = 'Weekly: ' + m.group(5), 'chapter %s' % m.group(6)
    elif 'TEST_ContextTesting_' in name:
        group, label = 'Experimental', name.split('_')[-1]
    elif 'W51_NewContext_Test' in name:
        group, label = 'Experimental', 'New context test ' + name[-2:]
    else:
        w = re.match(r'EncounterData_Weekly_\d+_([^_]+)_(.+)$', name)
        group, label = ('Weekly: ' + w.group(1), w.group(2)) if w else ('Experimental', name)
    encounters.append(dict(id=int(f[0]), name=name, group=group, label=label, diff=diff, bots=bots, player=player))
    n = fighters.get(int(f[1]), [])
    if len(n) == len(bots) and max(n, default=1) > 1:       # fighters: how many come for each enemy, only where it isn't one each
        encounters[-1]['fighters'] = [x or 1 for x in n]
encounters.sort(key=lambda e: (e['group'].startswith('Weekly'), e['group'], e['label']))

# Maps: arcade contexts (game mode 4894880264) with display names; location =
# lowest one for the division in the server's map rotation.
dist = json.load(open(A('maps-distribution.json')))['maps']
locs = {}
for v in dist.values():
    for s in 'SWAF':
        if 'wd' + s in v:
            locs.setdefault(v['wd' + s], set()).add(v['wl' + s])
names = {}
for line in open(A('divnames.txt'), encoding='utf-8'):
    f = line.rstrip('\n').split(' ', 3)
    names[int(f[0])] = f[3] if len(f) > 3 else ''
maps, layout = [], {}
for line in open(A('divs.txt')):
    head, _, modes = line.partition('|')
    f = head.split()
    div = int(f[1], 16)
    if '4894880264' in modes.split() and div in locs:
        nm = names.get(int(f[0]), '') or 'Map %X' % div
        layout[nm] = layout.get(nm, 0) + 1
        maps.append(dict(name=nm, layout=layout[nm], worldID=str(int(f[3], 16)), divisionID=str(div),
                         contextID=str(int(f[2], 16)), locationID=str(min(locs[div]))))
maps.sort(key=lambda m: (m['name'], m['layout']))

# Bots: BSD_TDM_<gender>_<faction>_<class>_RankN.
HERO = {
    'Knight_Champion': 'Warden', 'Knight_Assassin': 'Peacekeeper', 'Knight_Tank': 'Conqueror',
    'Knight_Hybrid': 'Lawbringer', 'Samurai_Champion': 'Kensei', 'Samurai_Assassin': 'Orochi',
    'Samurai_Tank': 'Shugoki', 'Samurai_Hybrid': 'Nobushi', 'Viking_Champion': 'Raider',
    'Viking_Assassin': 'Berserker', 'Viking_Tank': 'Warlord', 'Viking_Hybrid': 'Valkyrie',
    'Knight_DLC1_Centurion': 'Centurion', 'Samurai_DLC1_Ninja': 'Shinobi',
    'Knight_DLC2_Gladiator': 'Gladiator', 'DLC2_Viking_Highlander': 'Highlander',
    'DLC3_Viking_Huntress': 'Shaman', 'Samurai_DLC3_Ronin': 'Aramusha',
    'Chinese_DLC4_Dao': 'Tiandi', 'Chinese_DLC4_Shaolin': 'Shaolin', 'Chinese_DLC4_OldMaster': 'Jiang Jun',
    'Chinese_DLC5_Bodyguard': 'Nuxia', 'Knight_DLC5_BlackKnight': 'Black Prior',
    'Knight_H027_Warmonger': 'Warmonger', 'Samurai_H024Manslayer': 'Hitokiri',
    'Knight_H028_Gryphon': 'Gryphon', 'Viking_H025Zealot': 'Jormungandr', 'Chinese_H026Betrayer': 'Zhanhu',
    'Samurai_H029_Faceless': 'Kyoshin', 'Outlanders_H030PirateQueen': 'Pirate',
    'Outlanders_H031_Medjay': 'Medjay', 'Outlanders_H032Gazelle': 'Afeera', 'Outlanders_H033Aztec': 'Ocelotl',
    'Viking_H034Varangian': 'Varangian Guard', 'Samurai_H035Benkei': 'Sohei', 'Outlanders_H036Mongol': 'Khatun',
    'Outlanders_H037Fencer': 'Virtuosa', 'Chinese_H038Titan': 'Juren',
    'Knight_Paladin': 'Centurion (blue fire, special)', 'Samurai_Brawler': 'Arakure',
}
bots = []
for line in open(A('bsd_tdm.txt')):
    bid, name = line.split()
    m = re.match(r'BSD_TDM_(?:([MF])_)?(.+)_Rank(\d)$', name)
    if not m or any(x in m.group(2) for x in ('Starter', 'Tutorial', 'PerfTest')):
        continue
    hero = HERO.get(m.group(2), m.group(2).replace('_', ' '))
    gender = {'M': 'male', 'F': 'female'}.get(m.group(1), '')
    bots.append(dict(id=bid, hero=hero, gender=gender, rank=int(m.group(3)), name=name))
bots.sort(key=lambda b: (b['hero'], b['gender'], b['rank']))

# Modifiers with the game's own text: modifier +0x100 -> UIModifierData
# (mod_ui.txt from !objtext 33DDD78), its name/description text ids
# (uimod_ids.txt) and the localized strings (loctext.txt from !loctext).
# Modifiers without UI data are internal parts of others.
text = {}
for line in open(A('loctext.txt'), encoding='utf-8', errors='replace'):
    i, _, t = line.rstrip('\n').partition('\t')
    text[int(i)] = t.replace('�', ' ')
uitext = {}
for line in open(A('uimod_ids.txt')):
    u, n, d = map(int, line.split())
    uitext[u] = (text.get(n, ''), text.get(d, ''))
modui = {int(line.split()[0]): int(line.split()[1]) for line in open(A('mod_ui.txt'))}
mods = []
for line in open(A('modifiers.txt')):
    mid, name = line.split()
    short = name.replace('Modifier_Affix_Arcade_', '')
    game_name, desc = uitext.get(modui.get(int(mid), 0), ('', ''))
    category, _, desc = desc.partition('|')
    entry = dict(id=mid, name=short, internal=not game_name)
    if game_name:
        entry.update(title=game_name.strip(), category=category.strip(), desc=desc.strip())
    mods.append(entry)
mods.sort(key=lambda m: (m['internal'], m.get('title', m['name'])))

# The card's title and story text come from the base weekly adventure.
bases = []
for k, v in cat.items():
    c = v['obj'].get('components', {}).get('Component_Adventure')
    if v['obj'].get('subtype') != 'Quest_Adventure' or c['type'] != 'Scheduled':
        continue
    tag = c['tags'][0].split()[0]
    if 'TEST' in tag or 'Test' in tag:
        continue
    nm = re.sub(r'^Adventure_', '', tag)
    nm = re.sub(r'_?(\d+_)?(HandMade)?GameplayData$', '', nm).replace('_', ' ')
    bases.append(dict(itemId=k, name=nm, chapters=len(c['encounters'])))
bases.sort(key=lambda b: b['name'])

data = dict(encounters=encounters, maps=maps, bots=bots, modifiers=mods, bases=bases)
with open(os.path.join(paths.DATA, 'arcade_builder_data.js'), 'w', encoding='utf-8') as f:
    f.write('// Generated by tools/make_arcade_data.py\nwindow.ARCADE_DATA = ')
    json.dump(data, f, separators=(',', ':'))
    f.write(';\n')
print({k: len(v) for k, v in data.items()})

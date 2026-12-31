r"""menu_scenes.py: writes src/features/menu_scenes.h (for fh_menuscene: the main menu's background scene). The main menu
world (WorldMap) has extra contents switched on by live-event conditions (WorldUnitContentEntityList WorldMap_Official_..._DAC_Event_*);
each condition (CommunityEventDataActivationCondition) waits for one event number (u32 after its class id in gameobjectpc_00
9c0a872c5244b87f). This lists every event number that switches menu content, with a readable name. No game needed."""
import os, re, sys, struct
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import forge
fg = forge.Forge(os.path.join(forge.GAME, 'gameobjectpc_00.forge'))
d = fg.read([x for x in fg.entries if x[1] == 0x9c0a872c5244b87f][0])
names, menu, files = {}, {}, {}
for l in open(os.path.join(paths.OUT, 'objects_all.tsv'), encoding='utf-8', errors='replace'):
    a = l.rstrip('\n').split('\t')
    if len(a) < 5: continue
    if a[2] == 'CommunityEventDataActivationCondition': names[int(a[3], 16)] = a[4]
    if a[2] == 'WorldUnitContentEntityList' and a[4].startswith('WorldMap_'):
        m = re.search(r'(DAC_Event_\w+)$', a[4])
        if m and not m.group(1).endswith('_NOT'): menu.setdefault(m.group(1), []).append((a[0], a[1]))
    files.setdefault((a[0], a[1]), []).append((a[2], a[4]))
CLS = struct.pack('<I', 0x3ad40b93)
ev, i = {}, d.find(CLS)
while i >= 0:
    n = names.get(struct.unpack_from('<Q', d, i - 8)[0])
    if n: ev[n] = struct.unpack_from('<I', d, i + 5)[0]
    i = d.find(CLS, i + 1)
WORDS = {'TG': 'Testing grounds', 'DbD': 'Dead by Daylight', 'VoF': 'Visions of fire', 'GBChain': 'guard break chains', 'FHAnniversary': 'Anniversary',
         'FHAniversary': 'Anniversary', 'AssassiniETemplari': 'Assassins and Templars', 'CrossBrand': 'cross brand', 'VOTeaser': 'voice teaser',
         'ACShadow': "Assassin's Creed Shadows", 'ACValhalla': "Assassin's Creed Valhalla", 'ACEzio': 'Ezio', '2V2V2': '2v2v2', 'Aprils Fools': 'April Fools', 'Ramiels': "Ramiel's", 'MenuAudio': 'menu music'}
def pretty(n):
    m = re.match(r'DAC_Event_S(\d+)(?:_TU(\d))?(?:_CH(\d+))?_?(.*)$', n)
    if not m: return n
    s, tu, ch, rest = m.groups()
    rest = re.sub(r'PoP_?', 'Prince of Persia ', rest)
    rest = re.sub(r'_?CH(\d+)', lambda m: ' chapter %s' % m.group(1), rest)
    rest = re.sub(r'(\d+)Year', r'\1 year', rest)
    rest = rest.replace('_', ' ')
    for k, v in WORDS.items(): rest = re.sub(r'\b%s' % re.escape(k), v, rest)
    rest = re.sub(r'(?<=[a-z])(?=[A-Z])', ' ', rest)
    rest = re.sub(r'2v2v 2', '2v2v2', rest).replace('Aprils Fools', 'April Fools').replace('Ramiels', "Ramiel's")
    rest = re.sub(r'\s+', ' ', re.sub(r'(?<=[A-Za-z])(\d+)$', r' \1', rest)).strip()
    rest = rest[:1].upper() + rest[1:] if rest else 'Event'
    return 'Season %s: %s%s' % (s, rest, ' (chapter %s)' % ch if ch else '')
def visible(n):                                    # anything besides sound banks in its content lists: shows on the map
    return any(c != 'WorldUnitContentEntityList' and not nm.upper().startswith('SND_') for k in menu[n] for c, nm in files.get(k, ()))
rows, vis = {}, {}
for n in menu:
    e = ev.get(n)
    if e is None: continue
    rows.setdefault(e, pretty(n))
    vis[e] = vis.get(e, False) or visible(n)
rows = {e: n + (' - on the map' if vis[e] else ' - menu music only') for e, n in rows.items()}
with open(os.path.join(paths.REPO, 'src', 'features', 'menu_scenes.h'), 'w', encoding='utf-8', newline='\n') as f:
    f.write('/* made by research/generators/menu_scenes.py: live events that switch content of the main menu world, and a readable name */\n')
    f.write('static const struct { int event; const char *name; } g_menu_scenes[] = {\n')
    for e in sorted(rows): f.write('    { %d, "%s" },\n' % (e, rows[e].replace('"', "'")))
    f.write('};\n')
print(len(rows), 'scenes')

"""makes src/features/prop_table.h: the objects (Entity) of the game's archives that can be put into a match: crates, trees, rocks, statues, walls, bridges ... From
out\\objects_all.tsv (research/game_files/index_objects.py). Of the many copies of one thing (..._000, _001) one is enough. Two kinds:
- files of their own (head 0)
- parts of a map: the file of the map section is loaded (head = its first object), of which only the wanted one and what it needs are kept. The smallest section that has it.
A copy with a solid shape of its own comes before one without (out\\prop_shapes.tsv, prop_shapes.py), if its section isn't too big (loading a big one stops the picture).
For props.c.   python prop_table.py [out file]"""
import os, re, sys
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
SKIP2 = re.compile(r'.*(LandingPage|FamilyPortrait|Faceoff|MainMenu|Cubemap|EnvironmentA|Camera|Podium|Projector)', re.I)
SKIP = re.compile(r'\s*(Hero|Weapon|Ornament|med|smlu|melm|UI|rig|Template|TEST|TST|CHR|SND|Spawner|CP_|GP_GMI|GP_INT_BP|LD_|MM_|ElephantLever|TurboBreach|animal)|.*(LandingPage|Landingpage|FamilyPortrait|Faceoff|'
                  r'MainMenu|Cubemap|CubeMap|Fog_Area|EnvironmentA|Backdrop|Spawn|_Light|Light_|Camera|Podium)', re.I)
# the first object of a file can be loaded, unless many files begin with it: those are pieces of a map, and the loader refuses the id (GEN_VEG_Fir_Medium_A)
heads, first, inner, more, size, prev = {}, {}, {}, {}, {}, None
LADDER = re.compile(r'GP_INT_N_Ladder\d\dm(_GRP)?_\d{3}$')              # the ladders one can climb, 3 to 15 metres
SPIKES = re.compile(r'GP_INT_[A-Z]_(Saga_)?Spike(Barricade|Wall)(_2m)?(_0\dA)?_\d{3}$')      # the game's own spike traps
FIRES = re.compile(r'GP_INT_FireDamageVolume_(Small|Medium|Large)(CampFire|Fire)(_B)?(_Wind|_Village|_Optim)?_\d{3}$')      # and its fires
# everything else of the maps that can be seen: the things of the game's own events and traps (ice, levers, gates, vases ..), ground, water, stains, backdrops, lights, fires and weather
MORE = re.compile(r'(GP_INT|GEN|[A-Z]\d\d)_|GFX_(Fire|Env|Smoke|Dust|Water|Fog)', re.I)
NOT = re.compile(r'.*(_IC_|_EXC_|_WP_|_BK|InnerSpace|NavFlow|Trajectory|_Fix|Fix_|MonsterCloset|Closet|_CIN_|Template|Antiportal|TacticalView|KnightSpawn|Attackers|_Occlu|Blocker|Cookie|_GI_|WorldMap|MinimumInstall|SlowMotion|SkyIndirect|FillEnv|Sunbounce|GrassField|DestructionSequence|_Reveal|Preview|WMP|_ORI$|_REAL$)', re.I)
for l in open(os.path.join(paths.OUT, 'objects_all.tsv'), encoding='utf-8', errors='replace'):
    f = l.rstrip('\n').split('\t')
    if len(f) < 4: continue
    k, name = (f[0], f[1]), f[4].strip() if len(f) > 4 else ''
    size[k] = size.get(k, 0) + 1
    if k != prev:
        prev = k
        first[k] = (int(f[3], 16), f[2], name)
        heads.setdefault(int(f[3], 16), set()).add(k[1])            # (a file can be in more than one archive: that is still one)
    elif f[2] == 'Entity' and MORE.match(name) and first[k][1].startswith(('World', 'Entity')): more.setdefault(k, []).append((name, int(f[3], 16)))
    if f[2] == 'Entity' and (LADDER.match(name) or SPIKES.match(name) or FIRES.match(name) or re.match(r'(GEN|[A-Z]\d\d)_(STR|PRO|ROC|VEG)_', name)) and first[k][1].startswith('World'): inner.setdefault(k, []).append((name, int(f[3], 16)))
for l in open(os.path.join(paths.OUT, 'file_heads.tsv')):               # the map sections that begin with an object the index doesn't have: they are loaded by that one
    f = l.split('\t'); k = (f[0], f[1])
    if k in first: i = int(f[2], 16); heads[first[k][0]].discard(k[1]); first[k] = (i, 'WorldPart', ''); heads.setdefault(i, set()).add(k[1])
base = lambda n: re.sub(r'(_GRP)?_\d{3}$', '', n)
rows = {}
for k, (i, cls, name) in first.items():
    if cls not in ('Entity', 'EntityGroup') or not name or len(heads[i]) != 1 or size[k] > 400 or SKIP.match(name): continue
    rows.setdefault(base(name).lower(), (base(name), i, 0))
parts = {}                                                          # the kinds of parts of each placed object
for l in open(os.path.join(paths.OUT, 'prop_shapes.tsv'), encoding='utf-8'): f = l.rstrip('\n').split('\t'); parts.setdefault(f[1], set()).update(f[3].split(','))
solid = {i for i, p in parts.items() if 'RigidBodyComponent' in p}
shaped = {}
for k in sorted(inner, key=lambda k: size[k]):
    if len(heads[first[k][0]]) == 1 and size[k] <= 1500:
        for name, i in inner[k]:
            if not SKIP.match(name) and '%x' % i in solid: shaped.setdefault(base(name).lower(), (base(name), i, first[k][0]))
rows = {**rows, **shaped}
alone = sum(not r[2] for r in rows.values())
for k in sorted(inner, key=lambda k: size[k]):                      # the smallest files first
    if len(heads[first[k][0]]) != 1: continue
    for name, i in inner[k]:
        if not SKIP.match(name): rows.setdefault(base(name).lower(), (base(name), i, first[k][0]))
lights, extra = set(), 0
world = lambda k: not first[k][1].startswith('World')              # (the files that begin with an entity are pieces of maps too)
for want_solid in (True, False):
  for k in sorted(more, key=lambda k: (size[k] > 1500, world(k), size[k])):
    if len(heads[first[k][0]]) != 1 or (want_solid and (size[k] > 1500 or not world(k))): continue
    for name, i in more[k]:
        b = base(name)
        if want_solid and '%x' % i not in solid: continue
        if b.lower() in rows or len(b) > 60 or SKIP2.match(name) or NOT.match(b) or not re.match(r'\w+$', b) or 'Visual' not in parts.get('%x' % i, ()): continue
        light = re.match(r'[A-Z]\d\d_(?:LIG_)?(?:Ashfeld|Valkenheim|Myre)_?(?:[AB]_)*(.+?)(_\d\d[A-Z])?$', b)      # the maps have their lights again for every faction and time of the day: one of each kind
        if light and (light[1].lower() in lights or lights.add(light[1].lower())): continue
        rows[b.lower()] = (b, i, first[k][0]); extra += 1
rows = sorted(rows.values(), key=lambda r: r[0].lower())
out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'src', 'features', 'prop_table.h')
with open(out, 'w', encoding='utf-8', newline='\n') as f:
    f.write('/* made by research/generators/prop_table.py: objects that can be put into a match: name, id, the first object of the map section it is in (0 = a file of its own) */\n'
            'static const struct { const char *name; uint64_t id, head; } g_prop_table[] = {\n')
    for n, i, h in rows: f.write('    { "%s", 0x%xULL, %s },\n' % (n, i, '0x%xULL' % h if h else 0))
    f.write('};\n')
print(len(rows), 'objects,', alone, 'of them files of their own,', len(shaped), 'with a shape of their own,', extra, 'more that can be seen')

r"""looks_soldiers.py: writes src/features/looks_soldiers.h (soldiers' looks in Mixed looks): the soldiers' item
packs (Footman_ / Pikeman_ / Archer_..., only those the loader can fetch: a gamedatapc file of their own or an 8-byte entry) and a
readable name for every accessory that can be a soldier's whole-body look (the DLL keeps those of item type 10 it finds in the packs).
From objects_all.tsv and forge_entries.tsv (no game needed)."""
import sys, os, re
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
OUT = paths.OUT
files = set()
for l in open(os.path.join(OUT, 'forge_entries.tsv'), encoding='utf-8', errors='replace'):
    a = l.rstrip('\n').split('\t')
    if len(a) >= 3 and a[0].startswith('gamedatapc'): files.add(int(a[1], 16))
packs, acc = {}, {}
for l in open(os.path.join(OUT, 'objects_all.tsv'), encoding='utf-8', errors='replace'):
    a = l.rstrip('\n').split('\t')
    if len(a) < 5: continue
    i = int(a[3], 16)
    if a[2] == 'GameplayActorItemPack' and re.match(r'(?i)(footman|pikeman|archer)_', a[4]) and i in files: packs.setdefault(i, a[4])
    if a[2] == 'GameplayActorAccessoryDescriptor': acc.setdefault(i, a[4])
FACTION = {'knight': 'knight', 'viking': 'viking', 'samurai': 'samurai', 'chinese': 'wu lin', 'generic': ''}
def pretty(n):
    w = [x for x in re.split(r'_+', n) if x]
    low = [x.lower() for x in w]
    if not any(re.match(r'(footman|pikem[ae]n|archer|smlu)$', x) for x in low): return None
    if any(x in ('hand', 'rhand', 'lhand', 'shand', 'pseudoweapon', 'weapon') or x.endswith('hand') for x in low): return None
    kind = next(('Pikeman' if x.startswith('pikem') else x.capitalize() for x in low if re.match(r'(footman|pikem[ae]n|archer)$', x)), 'Soldier')
    fac = next((FACTION[x] for x in low if x in FACTION), '')
    second = 'setu' in low
    rest = [x for x, y in zip(w, low) if not re.match(r'(footman|pikem[ae]n|archer|smlu|setg|setu|all|default|knight|viking|samurai|chinese|generic|accesory|accessory)$', y)]
    txt = ' '.join(rest)
    txt = re.sub(r'(?i)\bs(?:eason)?\s*(\d+)\s*(?:tu\d)?', r'season \1 ', txt)
    txt = re.sub(r'(?i)\btu\d\b', '', txt)
    txt = re.sub(r'(?i)aprilfools(\d+)', r'April Fools \1', txt)
    txt = re.sub(r'(?i)(halloween|christmas|skeletonman)(\d+)', r'\1 \2', txt)
    txt = re.sub(r'\s+', ' ', txt).strip()
    name = kind + (', ' + fac if fac else '') + (': ' + txt if txt else '') + (' (second version)' if second else '')
    return name.replace('"', "'")
rows = sorted(((i, pretty(n)) for i, n in acc.items() if pretty(n)), key=lambda r: r[1].lower())
with open(os.path.join(paths.REPO, 'src', 'features', 'looks_soldiers.h'), 'w', encoding='utf-8', newline='\n') as f:
    f.write('/* made by research/generators/looks_soldiers.py: the soldiers\' item packs (loadable ones) and names for their looks (accessories) */\n')
    f.write('static const uint64_t g_ml_soldier_packs[] = {\n')
    for i, n in sorted(packs.items(), key=lambda x: x[1]): f.write('    0x%XULL,   /* %s */\n' % (i, n))
    f.write('};\nstatic const struct { uint64_t acc; const char *name; } g_ml_soldier_names[] = {\n')
    for i, n in rows: f.write('    { 0x%XULL, "%s" },\n' % (i, n))
    f.write('};\n')
print(len(packs), 'packs,', len(rows), 'names')

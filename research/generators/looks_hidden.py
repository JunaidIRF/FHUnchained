r"""looks_hidden.py [table]: the armour and weapon sets the game hides (AvailabilityRule 1) and that no hero skin uses, from the running game (read only).
table writes src/features/looks_hidden.h (their names; the game has none for most)."""
import os, re, sys, collections
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import fhmem
m = fhmem.Game(); B = m.base; NULL = B + 0x03E85DF8
hid = {int(i, 16): n for i, n in re.findall(r'\{ (0x[0-9A-F]{8}), "(\w+)" \}', open(os.path.join(paths.REPO, 'src', 'features', 'mixlooks.c'), encoding='utf-8').read())}
nm, where, files = {}, {}, collections.defaultdict(set)
for l in open(os.path.join(paths.OUT, 'objects_all.tsv'), encoding='utf-8', errors='replace'):
    r = l.rstrip('\n').split('\t')
    if len(r) < 5: continue
    if r[2] in ('Entity', 'GameplayActorArmorPartCollectionDescriptor', 'GameplayActorWeaponPartCollectionDescriptor'): nm.setdefault(int(r[3], 16), r[4]); where.setdefault(int(r[3], 16), (r[0], r[1]))
    if r[2] == 'Mesh': files[(r[0], r[1])].add(r[4])
def obj(h):
    if not h: return 0
    f = m.d(h + 0xC); return m.q(h) if not (f >> 26 & 1) and f >> 28 & 1 else 0
def ref(p):
    h = m.q(p)
    try: return 0 if not h or h == NULL else m.q(h + 0x10)
    except Exception: return 0
def oid(o): return m.q(m.q(o + 8) + 0x10) if m.q(o + 8) else 0
def lst(p): n = m.d(p + 8) & 0x3FFF; a = m.q(p) if n else 0; return [m.q(a + 8 * i) for i in range(n)]
hs = m.q(B + 0x0436A660); out = []; used = set()
heroes = [(hid.get(m.q(hh + 0x10)), obj(hh)) for hh in lst(hs + 0xD8)]
for n, hero in heroes:
    for ph in lst(hero + 0x60):
        pk = obj(ph)
        if not pk: continue
        for c in lst(pk + 0x120):
            c = obj(c)
            for b in (0xD8, 0x128): used |= {obj(x) for x in lst(c + 0x68 + b + 0x20)}
for n, hero in heroes:
    for ph in lst(hero + 0x60):
        pk = obj(ph)
        if not pk: continue
        for kind, at in (('armor', 0x48), ('weapon', 0x30)):
            for h in lst(pk + at):
                s = obj(h)
                if not s or m.d(s + 0x90) != 1: continue
                parts = [m.q(s + 0x60 + 8 * k) for k in range(3)]
                if any(p in used for p in parts): continue
                st = []
                for p in parts:
                    if not p: st.append(None); continue
                    bs = []
                    for f in ((0x140, 0x148) if kind == 'armor' else (0x128, 0x130)):
                        e = ref(p + f); bs.append(None if not e else bool(files.get(where.get(e), ())))
                    st.append(bs)
                out.append((n, kind, m.q(h + 0x10), nm.get(m.q(h + 0x10), '?'), m.d(s + 0x98 + 0x88), st, [m.d(p + 0x28) if p else 0 for p in parts]))
if __name__ == '__main__' and len(sys.argv) < 2:
    print(len(out), collections.Counter(o[1] for o in out), 'with a name of their own', sum(bool(o[4]) for o in out))
    for o in out: print(o[0], o[1], o[2], re.sub(r'^Hero_(Knight|Viking|Samurai|Chinese|Outlanders)_[A-Za-z0-9]+_Gear(Armor|Weapon)_(Unique_)?', '', o[3]), 'named' if o[4] else '-', o[5])

# names for the list: by hero + the rest of the set's own name
LABEL = {
 ('ChineseDLC4General', 'NPEventS08_00000_ACCesare'): "Cesare (Assassin's Creed)", ('ChineseDLC4General', 'NPEventS14_00001_POPPrince'): 'The Prince (Prince of Persia)',
 ('ChineseDLC4General', 'NPEventS14_00000_POPDarkPrince'): 'The Dark Prince (Prince of Persia)', ('KnightDLC1Centurion', 'NPEventS08_00001_ACEzio'): "Ezio (Assassin's Creed)",
 ('KnightDLC1Centurion', 'SetDbDTrapper_00000'): 'The Trapper (Dead by Daylight)', ('KnightDLC1Centurion', 'SetDbDTrapper'): 'The Trapper (Dead by Daylight)',
 ('KnightHybrid', 'NPholdencrossBody_00000'): 'Holden Cross', ('KnightHybrid', 'NPuniquemd01m_00000_HoldenCross'): 'Holden Cross, head 2', ('KnightHybrid', 'NPuniquehd01m_00000_HoldenCross'): 'Holden Cross, head 1',
 ('KnightTank', 'NPStone_00000'): 'Stone', ('SamuraiAssassin', 'NPioriArmor_00000'): 'Iori, armored', ('SamuraiAssassin', 'NPioriNaked_00000'): 'Iori, without armor',
 ('SamuraiAssassin', 'NPSet01aaTEMP_00000'): 'Unfinished Orochi set', ('SamuraiAssassin', 'NPTsuyoshihero_00000'): 'Tsuyoshi', ('SamuraiAssassin', 'NPiorifakerarmor_00000'): 'Fake Iori, armored',
 ('SamuraiAssassin', 'NPiorifakernaked_00000'): 'Fake Iori, without armor', ('SamuraiAssassin', 'Set01ao_Miniboss_00000'): "Spider Lady's Orochi", ('SamuraiDLC1Ninja', 'NPredsteelman_00000'): 'Red Steel man',
 ('SamuraiHybrid', 'NPMitsuko_00000'): 'Mitsuko', ('SamuraiHybrid', 'Set03aof_MiniBoss_00000'): "Spider Lady's Nobushi", ('SamuraiTank', 'NPKiyoshi_00000'): 'Kiyoshi', ('SamuraiTank', 'NPMamuro_00000'): 'Mamuro',
 ('SamuraiTank', 'NPHideyoshi_00000'): 'Hideyoshi', ('SamuraiTank', 'NPDaimyoMiniboss_00000'): 'Daimyo', ('VikingAssassin', 'NPHelvar_00000'): 'Helvar', ('VikingAssassin', 'NPSiv_00000'): 'Siv',
 ('VikingAssassin', 'Destiny2Boss_00000'): 'Boss (Destiny 2)', ('VikingAssassin', 'Destiny2Boss_00001'): 'Boss (Destiny 2)', ('SamuraiH024Manslayer', 'Set02ao_MiniBoss_00000'): "Spider Lady's Hitokiri",
 ('SamuraiChampion', 'NPuniquehd04f_00001_Ayu'): 'Ayu 2', ('SamuraiChampion', 'NPuniquemd04f_00001_Ayu'): 'Ayu 4', ('SamuraiChampion', 'NPuniquehd04f_00002_Ayu'): 'Ayu 3', ('SamuraiChampion', 'NPAyu_00000'): 'Ayu',
 ('SamuraiChampion', 'NPTokuhime_00000'): 'Tokuhime', ('SamuraiChampion', 'NPNobunaga_00000'): 'Nobunaga', ('SamuraiChampion', 'Set03aom_MiniBoss_00000'): "Spider Lady's Kensei",
 ('KnightAssassin', 'NPuniquemd01a_00000'): 'Mercy, head 2', ('KnightAssassin', 'NPMercy_00000'): 'Mercy', ('KnightChampion', 'NPSalavandar_00000'): 'Salavandar', ('KnightChampion', 'NPHorserider_00000'): 'Knight rider',
 ('KnightChampion', 'NPDaubeny_00000'): 'Daubeny', ('KnightChampion', 'AprilFools2021_LarrysDeadFace_00000'): 'Larry (April Fools 2021)', ('VikingChampion', 'NPTrialsOutroApprentice_00000'): 'Apprentice (trials ending)',
 ('VikingChampion', 'NPTrialsOutro_00000'): 'Apprentice (trials ending)', ('VikingChampion', 'NPRagnar_00000'): 'Ragnar', ('VikingChampion', 'NPuniquehd04m_00000_Ragnar'): 'Ragnar 2', ('VikingChampion', 'NPuniquemd04m_00000_Ragnar'): 'Ragnar 3',
 ('VikingHybrid', 'NPruna_00000'): 'Runa', ('VikingHybrid', 'NPuniquemd01f_00000_Runa'): 'Runa 2', ('VikingTank', 'NPTrialsGeneralApprentice_00000'): 'Apprentice general (trials)', ('VikingTank', 'NPgudmundr_00000'): 'Gudmundr',
 ('VikingTank', 'NPuniquemd05m_00000_Gudmundr'): 'Gudmundr 2', ('VikingTank', 'NPstigandr_00000'): 'Stigandr', ('VikingTank', 'NPuniquehd04m_00000_Stigandr'): 'Stigandr 2', ('VikingTank', 'NPuniquemd04m_00000_Stigandr'): 'Stigandr 3',
 ('VikingTank', 'NPgudmundrfakerset_00000'): 'Fake Gudmundr', ('VikingTank', 'NPGudmundrMug_00000'): "Gudmundr's mug",
}
def rest(n): return re.sub(r'^Hero_(Knight|Viking|Samurai|Chinese|Outlanders)_[A-Za-z0-9]+_Gear(Armor|Weapon)_(Unique_)?', '', n)
if __name__ == '__main__' and len(sys.argv) > 1 and sys.argv[1] == 'table':
    rows, num, miss = [], collections.Counter(), []
    for n, kind, sid, name, own, st, ty in out:
        r = rest(name)
        if 'NoVisual' in r or not any(b and True in b for b in st): continue          # nothing to see ("Empty hands" is in the list already)
        lab = LABEL.get((n, r))
        a = re.match(r'AprilFools22_(FullPlate|Leather)_(Sheep|Wolf)', r); u = re.match(r'NPunique[hm]d\d\d(a?[mfa]?)_', r)
        if a: lab = 'April Fools 2022, %s in %s' % (a[2].lower(), 'full plate' if a[1] == 'FullPlate' else 'leather')
        elif not lab and u:
            num[n] += 1; lab = 'Story warrior %d%s' % (num[n], {'m': ', male', 'f': ', female'}.get(u[1][-1:], ''))
        elif not lab and 'Template' in r: lab = 'Developer template'
        if not lab: miss.append((n, r)); continue
        # one model: one piece has it for every body it knows, the others are there but empty
        empty = [i for i, b in enumerate(st) if b and False in b]; full = [i for i, b in enumerate(st) if b and False not in b]
        car = full[0] if kind == 'armor' and empty and full else 3
        if '(' in lab: lab = lab.replace(' (', ', ').replace(')', '')
        lab += ' (whole hero skin)' if car < 3 else ' (story)' if kind == 'armor' and not a and not lab.startswith(('Story', 'Unfinished', 'Larry')) else ''
        rows.append((sid, car, lab, n, r))
    with open(os.path.join(paths.REPO, 'src', 'features', 'looks_hidden.h'), 'w', newline='\n') as f:
        f.write('/* made by research/generators/looks_hidden.py table: armour and weapon sets the game has but never offers (story characters, event bosses), and what\n'
                ' * we call them. carrier: 0-2 = the set is one model in that piece, the others are empty; 3 = separate pieces */\n'
                'static const struct { uint64_t set; uint8_t carrier; const char *name; } g_ml_hidden[] = {\n')
        for s, c, l, n, r in rows: f.write('    { %dULL, %d, "%s" },   /* %s %s */\n' % (s, c, l, n, r))
        f.write('};\n')
    print(len(rows), 'sets,', sum(r[1] < 3 for r in rows), 'one model; no name for', miss)

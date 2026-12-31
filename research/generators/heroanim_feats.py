"""makes src/features/feat_anims.h: which feats every hero has an animation for (the numbers of the FEAT000xx graphs in his moveset), from data/movedb.json.
Also the moves themselves, and for every feat one hero's move to copy (as few heroes as possible, each has to be loaded).
For featanim.c: a feat that is not one of his own is done with one of these. feat_carriers.tsv: measured in the game (hero, feat, not locked on, locked on), whether
another hero's throw in the place of this move comes ("real"); the others are listed as "no".   python heroanim_feats.py"""
import json, os, re, sys
R = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
d = json.load(open(os.path.join(R, 'data', 'movedb.json'), encoding='utf-8'))
rows, moves = [], []
good = {}
for l in open(os.path.join(R, 'research', 'generators', 'feat_carriers.tsv'), encoding='utf-8'):
    a, b, free, locked = l.rstrip('\n').split('\t')
    good[a, int(b)] = free == locked == 'real'
for h in d['heroes']:
    n = set()
    for k in h['own']:
        v = d['moves'].get(k)
        m = re.search(r'(?<!EVENT)FEAT0*(\d+)', v['g'] + ' ' + v['n']) if v and 'Reaction' not in v['g'] else None
        if m:
            n.add(int(m.group(1)))
            moves.append((h['name'], int(h['rootset'], 16), int(m.group(1)), int(k, 16), 'ALT' in v['g'] or v['n'].endswith(('_Idle', '_Duel'))))
    for k in h['shared']:                                       # variants he shares with others (Highlander's FEAT00068_Idle)
        v = d['moves'].get(k)
        m = re.search(r'(?<!EVENT)FEAT0*(\d+)', v['g']) if v and 'Reaction' not in v['g'] else None
        if m and int(m.group(1)) in n: moves.append((h['name'], int(h['rootset'], 16), int(m.group(1)), int(k, 16), True))
    if n: rows.append((h['name'], int(h['rootset'], 16), sorted(n)))
w = max(len(r[2]) for r in rows) + 1
src, left = [], {m[2] for m in moves if not m[4]}
first = ['Orochi', 'Valkyrie', 'Aramusha', 'Lawbringer', 'Raider']  # these five have all of the story's thrown and aimed ones
while left:                                                     # then the hero with the most of the feats still missing gives all of his
    b = first.pop(0) if first else max(rows, key=lambda r: (len({m[2] for m in moves if m[0] == r[0] and not m[4]} & left), r[0]))[0]
    for m in moves:
        if m[0] == b and not m[4] and m[2] in left: src.append((m[2], m[3], b)); left.discard(m[2])
with open(os.path.join(R, 'src', 'features', 'feat_anims.h'), 'w', encoding='utf-8', newline='\n') as f:
    f.write('/* made by research/generators/heroanim_feats.py: hero, root set, the feats he has an animation for (FEAT numbers, 0 = end), those of them that can\'t stand for others */\n')
    f.write('static const struct ft_anims { const char *hero; uint64_t rootset; uint8_t feat[%d], no[%d]; } g_ft_anims[] = {\n' % (w, w))
    for a, b, c in rows: f.write('    { "%s", 0x%xULL, { %s }, { %s } },\n' % (a, b, ', '.join(map(str, c + [0])), ', '.join(str(n) for n in c + [0] if not n or not good.get((a, n)))))
    f.write('};\n/* the moves: root set, feat, move id */\nstatic const struct { uint64_t rootset; uint8_t feat; uint64_t move; } g_ft_moves[] = {\n')
    for a, b, c, i, alt in moves: f.write('    { 0x%xULL, %d, 0x%xULL },\n' % (b, c, i))
    f.write('};\n/* the move another hero gets for this feat */\nstatic const struct { uint8_t feat; uint64_t move; } g_ft_source[] = {\n')
    for a, b, c in sorted(src): f.write('    { %d, 0x%xULL },      /* %s */\n' % (a, b, c))
    f.write('};\n')
print(len(rows), 'heroes, at most', w - 1, 'feats')

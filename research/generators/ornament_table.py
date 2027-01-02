"""ornament_table.py <objects_all.tsv>: writes src/features/ornament_table.h: every kind of ornament the game has, with the id each hero has it under (GameplayActorOrnamentDescriptor, named
Hero_<faction>_<hero>_Ornament_<kind>; heroes in the order of g_ml_heroes in mixlooks.c; 0 = this hero has none of that kind). The list of objects: research/scripts."""
import collections, os, re, sys
R = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'); src = open(os.path.join(R, 'src', 'features', 'mixlooks.c'), encoding='utf-8').read()
H = re.findall(r'\{ 0x[0-9A-F]{8}, "(\w+)" \}', src[:src.index('#define ML_HEROES')]); K = collections.defaultdict(dict)
for l in open(sys.argv[1], encoding='utf-8', errors='replace'):
    p = l.rstrip('\n').split('\t')
    if len(p) < 5 or p[2] != 'GameplayActorOrnamentDescriptor': continue
    m = re.match(r'Hero_([A-Za-z]+_[A-Za-z0-9]+)_(?:Orn\w*?)_(.*)', p[4]); K[m[2]][H.index(m[1].replace('_', ''))] = int(p[3], 16)
out = ['/* made by research/generators/ornament_table.py: the %d kinds of ornaments, their id for each of the %d heroes of g_ml_heroes (0 = not for this hero) */' % (len(K), len(H)),
       'static const struct { const char *kind; uint64_t id[%d]; } g_or_kinds[] = {' % len(H)]
out += ['    { "%s", { %s } },' % (k, ', '.join('0x%X' % K[k].get(i, 0) for i in range(len(H)))) for k in sorted(K)] + ['};']
open(os.path.join(R, 'src', 'features', 'ornament_table.h'), 'w', encoding='utf-8', newline='\r\n').write('\n'.join(out) + '\n'); print(len(K), 'kinds')

r"""feat_table.py: writes src/features/feat_table.h, every FeatDescriptor of the game data (objects_all.tsv of
research/game_files/index_objects.py): internal name, object id, and in how many data files it is (the map files
carry all normal feats, so those are loaded in every match; the story's own feats are only in the campaign's file)."""
import collections, os, sys
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
ids, files = {}, collections.defaultdict(set)
for l in open(os.path.join(paths.OUT, 'objects_all.tsv'), encoding='utf-8', errors='replace'):
    r = l.rstrip('\n').split('\t')
    if len(r) > 4 and r[2] == 'FeatDescriptor' and r[4]:
        oid = int(r[3], 16)
        if ids.setdefault(r[4], oid) != oid: print('two ids for', r[4], hex(ids[r[4]]), hex(oid))
        files[r[4]].add((r[0], r[1]))
out = os.path.join(paths.SRC, 'features', 'feat_table.h')
with open(out, 'w', encoding='utf-8', newline='\n') as f:
    f.write('/* made by research/generators/feat_table.py: every feat of build 70.737 (FeatDescriptor): internal name, object id,\n'
            ' * data files that have it (1 = only one file, e.g. the story\'s own feats in the campaign file) */\n')
    f.write('static const struct ft_feat { const char *name; uint64_t id; uint16_t files; } g_ft_feats[] = {\n')
    for n in sorted(ids, key=str.lower): f.write('    { "%s", 0x%xULL, %d },\n' % (n, ids[n], len(files[n])))
    f.write('};\n')
print(len(ids), 'feats ->', out)

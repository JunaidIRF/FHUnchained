"""makes src/features/bot_table.h: the bot characters (BotSpawnDescriptor) of the game's data, for bot_add_as and fh_bots.
Only the ones a match can load: most of the 523 are in the files of story maps and events, the game's loader refuses those (asked one by one with
fh_loadset in a match, build 70.737: all of Arcade_ except the Prince, and the Dark Prince, 51). Needs the object list of the knowledge base (research/ghidra/README.md: objects_all.tsv).   python bot_table.py"""
import os, sys
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
REFUSED = ('Arcade_Prince_Rank3',)
seen = {}
with open(os.path.join(paths.OUT, 'objects_all.tsv'), encoding='utf-8', errors='replace') as f:
    for l in f:
        p = l.rstrip('\n').split('\t')
        if len(p) >= 5 and p[2] == 'BotSpawnDescriptor' and '"' not in p[4]: seen[p[4][4:] if p[4].startswith('BSD_') else p[4]] = int(p[3], 16)
# those of the game modes' recipes (GameModeModificationRecipePack, gameobjectpc_00 f9a01d432f0c421f) are in memory in every match
ALWAYS = ('GMES25_W1_Apollyon_Knight_Champion', 'GMES25_W2-3_Apollyon_Knight_Champion', 'GME_Y2_W3_Apollyon_Knight_Champion')
seen = {n: i for n, i in seen.items() if (n.startswith('Arcade_') or n == 'GMEPOP_DarkPrince_Rank3' or n in ALWAYS) and n not in REFUSED}
out = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'src', 'features', 'bot_table.h')
with open(out, 'w', encoding='utf-8', newline='\n') as f:
    f.write('/* made by research/generators/bot_table.py: the bot characters of build 70.737 that a match can load (BotSpawnDescriptor, names without BSD_): name, object id */\n')
    f.write('static const struct { const char *name; uint64_t id; } g_bot_kinds[] = {\n')
    for n in sorted(seen, key=str.lower): f.write('    { "%s", 0x%xULL },\n' % (n, seen[n]))
    f.write('};\n')
print(len(seen), 'characters')

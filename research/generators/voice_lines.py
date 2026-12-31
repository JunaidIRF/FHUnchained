"""voice_lines.py: what the heroes shout in their own language at their special attacks ("Incredibilis!", "Miserum!"): writes src/features/voice_table.h (event, sound bank, name) for the API's voice_cries.
From the VoiceSoundSets of every hero in the archives (objects_all.tsv of index_objects.py): the game calls these lines NATSP (native speech); ONO in a name = a sound without words, those are left out.
The bank: out\\package_events.tsv (sound_packages.py), for the newer heroes out\\bank_events.tsv (bank_events.py)."""
import collections, os, re, struct, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.join(HERE, '..', 'game_files'), os.path.join(HERE, '..', '..', 'tools')]
import forge, paths
SOUND_EVENT = struct.pack('<I', 0xa2622cf6)
def fnv(s):                                              # Wwise's number of a name
    h = 2166136261
    for c in s.lower().encode(): h = h * 16777619 & 0xffffffff ^ c
    return h
files, names = collections.defaultdict(set), {}
for l in open(os.path.join(paths.OUT, 'objects_all.tsv'), encoding='utf-8', errors='replace'):
    a = l.rstrip('\n').split('\t')
    if len(a) >= 5 and a[2] == 'VoiceSoundSet': files[a[0]].add(a[1])
for arc in files:
    g = forge.Forge(os.path.join(forge.GAME, arc + '.forge')); at = {e[1]: e for e in g.entries}
    for fid in files[arc]:
        d = g.read(at[int(fid, 16)]); p = d.find(SOUND_EVENT)
        while p >= 0:
            if p + 24 < len(d):
                event, n = struct.unpack_from('<II', d, p + 16); s = d[p + 24:p + 24 + n] if n < 120 else b''
                if b'NATSP' in s and fnv(s.decode('latin1')) == event: names[event] = s.decode()
            p = d.find(SOUND_EVENT, p + 4)
bank, secs = collections.defaultdict(dict), {}
for l in open(os.path.join(paths.OUT, 'package_events.tsv')):
    e, b, _, t = l.rstrip('\n').split('\t')
    if int(e) in names: bank[int(e)][int(b)] = [float(x) for x in t.split()]
for l in open(os.path.join(paths.OUT, 'bank_events.tsv')):
    e, b = map(int, l.split())
    if e in names and e not in bank: bank[e][b] = []
words = re.compile(r'NATSP_\d+_|NATSP_NATS?P?|NATIVE|_SPK_|NATSP_RND')
# measured (all 426 sounds decoded, the loudest 0.4 s of each; a line has about -12 dB): events that also pick breaths of -23 to -46 dB, one line of -23 dB, one without a sound, one the game does not play
QUIET = re.compile(r'_MONGO_|_MDJAY_|_EZIOS_|WARMF_NATSP_04_|SSHG_NATSP_02_|HERAL_NATSP_05_')
rows, left = [], []
for e, n in sorted(names.items(), key=lambda x: x[1]):
    size = collections.Counter(b for x in bank for b in bank[x])
    b = max(bank[e], key=lambda b: size[b]) if bank[e] else None          # the hero's own bank, when it is in another one too
    t = max(bank[e][b] or [0]) if b else 0
    (rows if b and words.search(n) and 'ONO' not in n and not QUIET.search(n) else left).append((e, b, n, t))
with open(os.path.join(HERE, '..', '..', 'src', 'features', 'voice_table.h'), 'w', newline='\n') as f:
    f.write('/* Made by research/generators/voice_lines.py: what the heroes shout in their own language at their special attacks: Wwise event, its sound bank, the game\'s name of it. Do not edit. */\n')
    f.write('static const struct { uint32_t event, bank; const char *name; } g_vc_lines[] = {\n')
    for e, b, n, t in rows: f.write('    { %uu, %uu, "%s" },%s\n' % (e, b, n, '   /* %.1f s */' % t if t else ''))
    f.write('};\n')
print(len(names), 'lines,', len(rows), 'with words in', len({r[1] for r in rows}), 'banks; seconds known of', sum(r[3] > 0 for r in rows), 'longest', sorted(r[3] for r in rows)[-6:])
print('left out:', [x[2][-34:] for x in left][:200:9])

"""movedb_dodge.py <movedb.json> <out dodge.json>
Which attacks can't be dodged in the game as it is (2026-12-19, research/findings/undodgeable.md), read from the data files: a move's clip
tag containers <u64 id><u32 0x42F350E6> with tag 9 (Fight_Dodge) and their window (ActorFightClipTiming <u64 id><u32 crc>, u32 type,
i32 start, i32 end). Result: {move id: {"dodge": [[start, end], ...], "parry": [...]}} for the moves of movedb.json."""
import sys, os, struct, json, zlib, collections
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import forge
NODE = struct.pack('<I', zlib.crc32(b'ActorFightDecisionClipNode')); TAG = struct.pack('<I', 0x42F350E6)
TIM = struct.pack('<I', zlib.crc32(b'ActorFightClipTiming'))
want = {int(k, 16) for k in json.load(open(sys.argv[1], encoding='utf-8'))['moves']}
def find_all(b, pat):
    i = b.find(pat)
    while i >= 0: yield i; i = b.find(pat, i + 1)
res = {}; odd = collections.Counter(); dump = os.environ.get('DUMP')
for f in sorted(os.listdir(forge.GAME)):
    if not (f.lower().startswith('gameobjectpc') and f.lower().endswith('.forge')): continue
    fg = forge.Forge(os.path.join(forge.GAME, f))
    for e in fg.entries:
        try: d = fg.read(e)
        except Exception as x: odd['unreadable'] += 1; continue
        if NODE not in d: continue
        nodes = [(p - 8, struct.unpack_from('<Q', d, p - 8)[0]) for p in find_all(d, NODE) if p >= 8]
        nodes = [n for n in nodes if n[1] in want]
        for i, (p, oid) in enumerate(nodes):
            if oid in res: continue
            end = nodes[i + 1][0] if i + 1 < len(nodes) else min(len(d), p + 60000)
            span = d[p:end]; r = {}; ts = list(find_all(span, TAG))
            for k, t in enumerate(ts):
                tag = struct.unpack_from('<I', span, t + 4)[0]
                if dump and int(dump, 16) == oid: print(tag, span[t - 8:t + 60].hex(' ', 4))
                if tag not in (8, 9): continue
                lim = ts[k + 1] if k + 1 < len(ts) else t + 80
                x = span.find(TIM, t, lim)
                w = list(struct.unpack_from('<Iii', span, x + 4))[1:] if x > 0 else None
                r.setdefault('dodge' if tag == 9 else 'parry', []).append(w)
            r['n'] = len(ts); res[oid] = r
    print(f, len(res), flush=True)
json.dump({'%x' % k: v for k, v in res.items()}, open(sys.argv[2], 'w'), separators=(',', ':'))
print('moves', len(res), 'of', len(want), dict(odd))
# into movedb.json: "undodgeable" 0 = an attack with a dodge window (the edit can take it away), 1 = the game's own undodgeable attack
# (a weapon attack with a parry window and no dodge window); the others (grabs, parts without a hit) get no value
db = json.load(open(sys.argv[1], encoding='utf-8')); n = [0, 0]
for k, m in db['moves'].items():
    m.pop('undodgeable', None); r = res.get(int(k, 16))
    if not r or not m.get('a'): continue
    own = not any(w is None or w[1] > w[0] for w in r.get('dodge', []))
    if own and not r.get('parry'): continue
    m['undodgeable'] = int(own); n[own] += 1
json.dump(db, open(sys.argv[1], 'w', encoding='utf-8'), separators=(',', ':'))
print('movedb: %d attacks can be dodged, %d can not' % tuple(n))

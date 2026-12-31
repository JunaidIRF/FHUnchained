r"""fieldnames.py: resolve the type registry's unnamed field hashes (registry_70737.txt of regdump.py: "?0x<crc32>")
into names. Field names are hashed with the standard CRC-32 of the name (like class ids), e.g. CanUnbalance.

Phase A (global, high confidence): every known string as a whole name (exe strings: strings.tsv, the
  crc dictionary of live_memory/crcnames.py, class / enum / field names of the registry, object names of
  objects_all.tsv if present), also with the first letter upper-cased.
Phase B (per class, "context"): PascalCase words of the class, its parents, its field types and its named fields
  (the context, at most 60 words) combined with the 3000 most common words of all known names:
  ctx+word, word+ctx, ctx+ctx, ctx+ctx+ctx, ctx+word+ctx... (see gen()), checked only against that class's unknown
  hashes (keeps chance matches rare: about candidates x unknowns / 2^32 per class).
Output: paths.OUT\fieldnames.tsv (hash, name, phase, class) and registry_named.txt (the registry with the
names filled in; phase B names marked "~"). Progress: build\reports\fieldnames.log. Runs for a while (phase B).
"""
import os, re, sys, zlib, time, collections

sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
REG = os.path.join(paths.DUMPS, 'registry_70737.txt')
OUT = paths.OUT
LOG = open(paths.report('fieldnames.log'), 'a', encoding='utf-8')
def log(*a):
    s = time.strftime('%H:%M:%S ') + ' '.join(str(x) for x in a); print(s, flush=True); LOG.write(s + '\n'); LOG.flush()

# ---- the registry
classes = []           # dict(name, parent, lines=[...], fields=[(off, type, nameOrNone, hash, typename)])
cur = None
rx_cls = re.compile(r'== (\S+) 0x([0-9a-f]+) parent (\S+)')
rx_fld = re.compile(r'   \+0x([0-9a-f]+) type (\S+)\s+(\S+)\s*(\S*)')
for ln in open(REG, encoding='utf-8', errors='replace'):
    ln = ln.rstrip('\n')
    mm = rx_cls.match(ln)
    if mm:
        cur = {'name': mm.group(1), 'parent': mm.group(3), 'head': ln, 'fields': []}; classes.append(cur); continue
    mf = rx_fld.match(ln)
    if mf and cur is not None:
        nm = mf.group(3)
        h = int(nm[3:], 16) if nm.startswith('?0x') else zlib.crc32(nm.encode())
        cur['fields'].append({'line': ln, 'name': None if nm.startswith('?0x') else nm, 'hash': h, 'type': mf.group(4)})
byname = collections.defaultdict(list)
for c in classes: byname[c['name']].append(c)
unknown = {f['hash'] for c in classes for f in c['fields'] if f['name'] is None}
log('registry: %d classes, %d fields, %d unknown hashes' % (len(classes), sum(len(c['fields']) for c in classes), len(unknown)))

# ---- known strings
known = set()
for c in classes:
    known.add(c['name'])
    for f in c['fields']:
        if f['name']: known.add(f['name'])
        if f['type']: known.add(f['type'])
import crcnames; known.update(crcnames.names().values())
sp = os.path.join(OUT, 'strings.tsv')
if os.path.exists(sp):
    for ln in open(sp, encoding='utf-8', errors='replace'):
        t = ln.rstrip('\n').split('\t')
        if len(t) >= 3 and 2 <= len(t[-1]) <= 80: known.add(t[-1].strip('"'))
op = os.path.join(OUT, 'objects_all.tsv')
if os.path.exists(op):
    for ln in open(op, encoding='utf-8', errors='replace'):
        t = ln.rstrip('\n').split('\t')
        if len(t) >= 5 and t[4]: known.add(t[4])
log('known strings:', len(known))

found = {}                                     # hash -> (name, phase)
import glob as _glob                           # earlier runs (fieldnames_v*.tsv) are kept: the union is written
for _p in sorted(_glob.glob(os.path.join(OUT, 'fieldnames_v*.tsv'))):
    for _ln in open(_p, encoding='utf-8'):
        _t = _ln.rstrip('\n').split('\t')
        if len(_t) >= 3 and not _ln.startswith('#'):
            _h = int(_t[0], 16)
            if _h in unknown and (_h not in found or (_t[2] == 'A' and found[_h][1] != 'A')): found[_h] = (_t[1], _t[2])
log('names kept from earlier runs:', len(found))
def phase_a():
    n = 0
    for s in known:
        for v in (s, s[:1].upper() + s[1:]):
            h = zlib.crc32(v.encode('latin-1', 'ignore'))
            if h in unknown and h not in found: found[h] = (v, 'A'); n += 1
    log('phase A: %d hashes named' % n)

rx_word = re.compile(r'[A-Z]+(?=[A-Z][a-z])|[A-Z]?[a-z]+|[A-Z]+|\d+')
def words(s): return [w[:1].upper() + w[1:] for w in rx_word.findall(s.replace('_', ' '))]

def phase_b():
    freq = collections.Counter()
    for s in known:
        if len(s) <= 60 and re.fullmatch(r'[A-Za-z0-9_]+', s): freq.update(set(words(s)))
    vocab = [w for w, _ in freq.most_common(int(os.environ.get('FHU_VOCAB', '3000'))) if len(w) >= 2]   # FHU_VOCAB: more words, longer run
    log('phase B: vocab %d words' % len(vocab))
    vb = [(w, zlib.crc32(w.encode())) for w in vocab]
    t0 = time.time(); total = 0; named = 0
    todo = [c for c in classes if any(f['name'] is None and f['hash'] not in found for f in c['fields'])]
    for ci, c in enumerate(todo):
        targets = {f['hash'] for f in c['fields'] if f['name'] is None and f['hash'] not in found}
        if not targets: continue
        ctx = []
        p, seen = c, set()
        while p and p['name'] not in seen and len(ctx) < 60:      # class, parents, field types, named fields
            seen.add(p['name'])
            ctx += words(p['name'])
            for f in p['fields']:
                if f['type']: ctx += words(f['type'])
                if f['name']: ctx += words(f['name'])
            p = byname.get(p['parent'], [None])[0]
        ctx = list(dict.fromkeys(w for w in ctx if len(w) >= 2))[:60]
        def hit(s):
            n = 0
            for v in (s, s + 's'):                                # arrays are mostly plural (DefensePhases)
                h = zlib.crc32(v.encode())
                if h in targets and h not in found: found[h] = (v, 'B'); targets.discard(h); n += 1
            return n
        n = 0
        for a in ctx:
            n += hit(a)
            for b in ctx:
                ab = a + b; n += hit(ab)
                for d in ctx: n += hit(ab + d)
            ca = zlib.crc32(a.encode())
            for w, cw in vb:                                       # ctx+word and word+ctx (and plural)
                c1 = zlib.crc32(w.encode(), ca)
                if c1 in targets or zlib.crc32(b's', c1) in targets: n += hit(a + w)
                c2 = zlib.crc32(a.encode(), cw)
                if c2 in targets or zlib.crc32(b's', c2) in targets: n += hit(w + a)
        total += len(ctx) * (len(ctx) * (len(ctx) + 1) + 2 * len(vb) + 1)
        named += n
        if ci % 200 == 0: log('phase B: %d/%d classes, %d named, %.0f M candidates, %.0f s' % (ci, len(todo), named, total / 1e6, time.time() - t0))
    log('phase B: done, %d named' % named)

def write():
    with open(os.path.join(OUT, 'fieldnames.tsv'), 'w', encoding='utf-8') as f:
        f.write('# hash\tname\tphase (A = a known string, B = words of the class context)\n')
        for h, (n, p) in sorted(found.items(), key=lambda x: x[1][0]): f.write('%08x\t%s\t%s\n' % (h, n, p))
    with open(os.path.join(OUT, 'registry_named.txt'), 'w', encoding='utf-8') as f:
        for c in classes:
            f.write(c['head'] + '\n')
            for fl in c['fields']:
                ln = fl['line']
                if fl['name'] is None and fl['hash'] in found:
                    n, p = found[fl['hash']]
                    ln = ln.replace('?0x%08x' % fl['hash'], (n if p == 'A' else '~' + n).ljust(11)).replace('?0x%x' % fl['hash'], (n if p == 'A' else '~' + n))
                f.write(ln + '\n')
    left = len(unknown - set(found))
    log('written: %d of %d unknown hashes named (%d still unknown)' % (len(found), len(unknown), left))

phase_a(); write()
if '--a-only' not in sys.argv: phase_b(); write()

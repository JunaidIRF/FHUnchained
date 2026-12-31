"""movedb_links.py <scan_dir> <out links.json> [movegraph live dump ...]
Step 3 data: every move's length and links, read from the data files (marks.pkl from movedb_scan.py).
Serialized ActorFightDecisionClipNode (checked against the game's memory, Warden in training 2026-12-08):
  links: DecisionClipBranching objects <u64 id><u32 0x482BDF40> ... conditions ..., u32 TargetType, the target's
    8-byte id (a move node or a "Link To <graph>" node), ..., then its DecisionBranchingTiming
    <u64 id><u32 0x7706B5C2> u32 type (2 = window, 1 = at the end), i32 start, i32 end (frames, 30/s),
    u32 delay type, i32 delay value, u8.
  length (DecisionClipNode +0x2F0, frames): after the clip name <u32 n><name>, u8, the clip events; the i32 that
    is followed by the node's 7 flag bytes (+0x310..+0x316, each 0/1) and the cosmetic timing count (u32), whose
    first element is an ActorCosmeticClipTiming; with count 0, by the welder group id and its phase list (empty or
    starting with a WelderParameterPhase). A link without timing has the byte 03 instead of the timing object."""
import sys, os, struct, pickle, json, re, collections
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import forge
scan, outp = sys.argv[1], sys.argv[2]
files = pickle.load(open(os.path.join(scan, 'marks.pkl'), 'rb'))
BR = struct.pack('<I', 0x482BDF40); TI = struct.pack('<I', 0x7706B5C2); COS = 0x18A0AD9C
known = set()
for fk, (size, ms) in files.items():
    for m in ms:
        known.add(m[1])                     # any object can be a link target (move, "Link To" node, root...)
want = collections.defaultdict(list); seen = set()
for fk, (size, ms) in files.items():
    for i, m in enumerate(ms):
        if m[2] == 'ActorFightDecisionClipNode' and m[1] not in seen: seen.add(m[1]); want[fk].append(i)
def find_all(b, pat):
    out = []; i = b.find(pat)
    while i >= 0: out.append(i); i = b.find(pat, i + 1)
    return out
DPH = struct.pack('<I', 0x2459006F); MPH = struct.pack('<I', 0x1B5425C3)
def phase_sums(span):
    """sum of the defense phase durations and of the movement phase durations (u32 right after the class id)"""
    out = set()
    for pat in (DPH, MPH):
        t = sum(struct.unpack_from('<I', span, x + 4)[0] for x in find_all(span, pat) if x >= 8 and x + 8 <= len(span))
        if t: out.add(t)
    return out
def length_of(span, after):
    """the node length. Candidates: an i32 L (1..20000) at/after 'after' followed by 7 bytes in {0,1} and the
    cosmetic timing list; strong = that list's first element is an ActorCosmeticClipTiming, or it is empty and a
    non-zero welder group id + a phase list starting with a WelderParameterPhase follow. Take the first strong
    candidate (else the first); readings of the same bytes 1-3 bytes away can also fit (a byte before the real
    length): among those the one equal to the sum of the node's phase durations wins, then a strong one, then the
    smaller value. Checked: 5848/5848 moves loaded in the menu, 335/335 Warden moves in training."""
    sums = phase_sums(span); cands = []
    for x in range(after, len(span) - 16):
        L = struct.unpack_from('<i', span, x)[0]
        if not (0 < L <= 20000): continue
        if any(c > 1 for c in span[x + 4:x + 11]): continue
        c = struct.unpack_from('<I', span, x + 11)[0]
        if c > 64: continue
        st = False
        if c > 0:
            if not (x + 28 <= len(span) and span[x + 15] == 0 and struct.unpack_from('<I', span, x + 24)[0] == COS): continue
            st = True
        elif x + 40 <= len(span):
            wg = struct.unpack_from('<Q', span, x + 15)[0]; n = struct.unpack_from('<I', span, x + 23)[0]
            st = bool(wg and n and span[x + 27] == 0 and struct.unpack_from('<I', span, x + 36)[0] == 0xE63C5052)
            if not st and n != 0: continue
        cands.append((L, x, st))
        if st: break                                   # the first strong one; neighbours are already collected
    if not cands: return None, None
    for x in range(cands[-1][1] + 1, min(cands[-1][1] + 4, len(span) - 16)):   # readings just after it
        L = struct.unpack_from('<i', span, x)[0]
        if 0 < L <= 20000 and not any(c > 1 for c in span[x + 4:x + 11]): cands.append((L, x, False))
    st = [c for c in cands if c[2]]
    f = (st or cands)[0]
    group = [c for c in cands if f[1] - 3 <= c[1] <= f[1] + 3]
    best = max(group, key=lambda c: (c[0] in sums, c[2], -c[0]))
    return best[0], best[1]
res = {}; bad = collections.Counter()
for a in sorted({fk[0] for fk in want}):
    fg = forge.Forge(os.path.join(forge.GAME, a + '.forge'))
    for e in fg.entries:
        fk = (a, e[1])
        if fk not in want: continue
        d = fg.read(e); ms = files[fk][1]
        for i in want[fk]:
            p0, oid = ms[i][0], ms[i][1]
            end = ms[i + 1][0] if i + 1 < len(ms) else len(d)
            span = d[p0:end]
            # header: <u64 id><u32 class><9 bytes><u32 n><name>, then the node's own links: u32 count, then per link
            # u8 0 + <u64 id><u32 0x482BDF40> ... its timing (33 bytes) ends right before the next link (or the clip name)
            n0 = struct.unpack_from('<I', span, 0x15)[0] if len(span) > 0x19 else 0
            pos = 0x19 + n0
            nl = struct.unpack_from('<I', span, pos)[0] if pos + 4 <= len(span) else 0
            pos += 4
            tis = [t - 8 for t in find_all(span, TI) if t >= 8]
            brs_all = [x - 8 for x in find_all(span, BR) if x >= 8]
            links = []; okp = nl < 200
            def is_name(x):
                if x + 5 > len(span): return False
                n = struct.unpack_from('<I', span, x)[0]
                return 0 < n < 200 and x + 4 + n <= len(span) and all(32 <= c < 127 for c in span[x + 4:x + 4 + n])
            for k in range(nl if okp else 0):
                if not (pos + 13 <= len(span) and span[pos] == 0 and span[pos + 9:pos + 13] == BR): bad['link list not parsed'] += 1; okp = False; break
                b0 = pos + 1
                def ends_here(P):
                    if k + 1 < nl: return P + 13 <= len(span) and span[P] == 0 and span[P + 9:P + 13] == BR
                    return is_name(P)
                cand = sorted([(t + e, t) for t in tis if t > b0 for e in (33, 34) if ends_here(t + e)] +
                              [(P, None) for P in range(b0 + 13, len(span)) if span[P - 1] == 3 and ends_here(P)])
                if not cand: bad['link end not found'] += 1; okp = False; break
                P, t = cand[0]
                lim = t if t is not None else P - 1
                nested = [(x, min([u for u in tis if u > x] or [lim])) for x in brs_all if b0 < x < lim]
                tg = [x for x in range(b0 + 12, lim - 7) if struct.unpack_from('<Q', span, x)[0] in known
                      and struct.unpack_from('<Q', span, x)[0] != oid and not any(nb <= x < nt + 33 for nb, nt in nested)]
                if len(tg) != 1: bad['links with %d target candidates' % len(tg)] += 1
                target = '%x' % struct.unpack_from('<Q', span, tg[0])[0] if tg else None
                if t is None: links.append([target, 0, None, None, None, None]); bad['links without timing'] += 1
                else:
                    ty, st, en, dt, dv = struct.unpack_from('<IiiIi', span, t + 12)
                    links.append([target, ty, st, en, dt, dv])
                pos = P
            # clip name, u8, u32 event count, the events; the length follows them
            L = None
            if okp and is_name(pos):
                after = pos + 4 + struct.unpack_from('<I', span, pos)[0] + 1 + 4
                L, at = length_of(span, after)
            if L is None: bad['no length'] += 1
            res['%x' % oid] = {'len': L, 'links': links}
    print(a, len(res), flush=True)
json.dump(res, open(outp, 'w'), separators=(',', ':'))
print('moves', len(res), 'problems', dict(bad))
# check against live dumps (movegraph.py output: '### name (graph g, id X' / node+0x2d0 ... | +0x2f0 L | / LINK -> ...[id] | timing ...: w w w)
for chk in sys.argv[3:]:
    cur = None; n_len = ok_len = n_l = ok_l = 0; mism = []
    live = collections.defaultdict(lambda: {'len': None, 'links': []})
    for line in open(chk, encoding='utf-8'):
        m = re.match(r'### .*\bid ([0-9a-f]+),', line)
        if m: cur = m.group(1); continue
        m = re.search(r'\+0x2f0 (\d+)', line)
        if m and cur: live[cur]['len'] = int(m.group(1))
        m = re.search(r'LINK -> (.*?) \| timing DecisionBranchingTiming: ([0-9a-f]{8}) ([0-9a-f]{8}) ([0-9a-f]{8})', line)
        if m and cur:
            t = re.search(r'\[([0-9a-f]+)\]$', m.group(1))
            live[cur]['links'].append([t.group(1) if t else '?', int(m.group(2), 16), int(m.group(3), 16), int(m.group(4), 16)])
    for nid, v in live.items():
        if nid not in res: continue
        n_len += 1; ok_len += res[nid]['len'] == v['len']
        if res[nid]['len'] != v['len'] and len(mism) < 6: mism.append(('len', nid, res[nid]['len'], v['len']))
        got = [l[:4] for l in res[nid]['links'] if l and l[1] != 0]       # live dump lists only links with a timing
        got = [([('?' if v['links'][j][0] == '?' else g[0])] + g[1:]) if g and j < len(v['links']) else g for j, g in enumerate(got)]
        n_l += 1; ok_l += got == v['links']
        if got != v['links'] and len(mism) < 12: mism.append(('links', nid, got, v['links']))
    print('check %s: length %d/%d, links %d/%d' % (os.path.basename(chk), ok_len, n_len, ok_l, n_l), mism)

r"""chaindump.py <out.json> [load]: what follows what, and with which button, read from the running game (read only): for every "Link To ..." node that is
loaded its moves with the buttons their conditions ask for. load = first every hero's moves (fh_loadset, in a match or the menu). The result is
data/movechains.json: { "sets": [[["<move id>", "<buttons>"], ...], ...], "links": { "<link node id>": <index in sets> } }; the chain view of the move editors uses it.
Buttons: light_l/_r/_t, heavy_l/_r/_t, guardbreak, zone, dodge, feint, block, emote, sprint; "a+b" = both asked for, "" = no button (always, or on a hit)."""
import json, os, re, struct, sys, time
H = os.path.dirname(os.path.abspath(__file__)); R = os.path.join(H, '..', '..')
sys.path[:0] = [os.path.join(R, 'tests', 'live'), os.path.join(R, 'tools')]
import fhmem, fhlive as G
VT_LINK, VT_INPUT, VT_COMP = 0x33B3290, 0x33D1F40, None
D = json.load(open(os.path.join(R, 'data', 'movedb.json'), encoding='utf-8'))
if 'load' in sys.argv:
    for h in D['heroes']:
        print(h['name'], ' / '.join(G.cmd('fh_loadset ' + h['rootset'], 30))[:100], flush=True)
    time.sleep(8)
M = fhmem.Game(); B = M.base
cache = {}
def page(a):
    p = a & ~0xFFF
    if p not in cache: cache[p] = M.rd(p, 4096)
    return cache[p]
def rd(a, n):
    o = a & 0xFFF
    if o + n <= 4096:
        b = page(a) if 0x10000 < a < 0x7FFFFFFFFFFF else None
        return b[o:o + n] if b else None
    return M.rd(a, n)
q = lambda a: struct.unpack('<Q', rd(a, 8) or bytes(8))[0]
d = lambda a: struct.unpack('<I', rd(a, 4) or bytes(4))[0]
def arr(a):
    n = d(a + 8) & 0x3FFF; p = q(a)
    return [q(p + 8 * i) for i in range(n)] if p and n < 400 else []
names = {}
def cls(o):
    vt = q(o)
    if not B < vt < B + 0x6000000: return ''
    if vt not in names:
        f = q(vt + 56); b = rd(f, 8) or b''
        s = b''
        if b[:3] == b'\x48\x8d\x05':
            s = M.rd(q(f + 7 + struct.unpack('<i', b[3:7])[0] + 0x40), 64) or b''
        names[vt] = s.split(b'\0')[0].decode('latin1')
    return names[vt]
STANCE = {2: '_l', 3: '_r', 4: '_t'}
def buttons(c, deep=0):
    """(set of buttons) a condition asks for"""
    if not c or deep > 6: return set()
    k = cls(c); no = (rd(c + 0xC, 1) or b'\0')[0]
    if k == 'DecisionCompositeCondition':
        s = set()
        for x in arr(c + 0x20): s |= buttons(x, deep + 1)
        return set() if no else s
    if k != 'ActorInputStateDecisionCondition': return set()
    s = set()
    l, h = d(c + 0x18), d(c + 0x28)
    if l in STANCE: s.add('light' + STANCE[l])
    elif l == 1 and no or d(c + 0x1C) in (1, 2): s.add('light')
    if h in STANCE: s.add('heavy' + STANCE[h])
    elif h == 1 and no or d(c + 0x2C) in (1, 2): s.add('heavy')
    for o, v, n in ((0x40, (1, 2), 'guardbreak'), (0x3C, (1,), 'zone'), (0x50, (1,), 'dodge'), (0x94, (2,), 'feint'), (0x60, (1,), 'block'), (0x58, (1, 2), 'sprint')):
        if d(c + o) in v and not no: s.add(n)
    if d(c + 0x7C) and not no: s.add('emote')
    return s
def named(s):
    for g in ('light', 'heavy'):
        if g in s and any(x.startswith(g + '_') for x in s): s = s - {g}      # (the side says it)
    return '+'.join(sorted(s))
isnode = lambda o: o and q(o) == B + fhmem.MOVE_NODE_VT
memo = {}
def links(bs, have, seen, out):
    for b in bs:
        if not b: continue
        s = have | buttons(q(b + 0x38)); n = q(b + 0x50)
        if not n: continue
        if isnode(n): out.append((n, s))
        elif q(n) == B + VT_LINK: follow(n, s, seen, out)
        elif cls(n) == 'DecisionGraphEntry': links(arr(n + 0x60), s, seen, out)
def graph(g, have, seen, out):
    if not g or g in seen or len(seen) > 400: return
    seen = seen | {g}; k = cls(g)
    if 'Container' in k:
        for x in arr(g + 0x60): graph(q(x + 0x70) if cls(x) == 'DecisionSubRootNode' else x, have, seen, out)
    elif 'Graph' in k: links(arr(g + 0xB0), have, seen, out)
def follow(n, have, seen, out):
    h = q(n + 0x60); t = q(h) if h else 0
    if t and isnode(t): out.append((t, have)); return
    h = q(n + 0x58); g = q(h) if h else 0
    graph(g, have, seen, out)
t0 = time.time(); nodes = {}
M.scan_ptr(B + VT_LINK, lambda a, raw, i: nodes.setdefault(struct.unpack_from('<Q', raw, i + 0x18)[0], a) if i + 0x68 <= len(raw) else None)
print(len(nodes), 'link nodes', round(time.time() - t0), 's', flush=True)
want = set(D['targets']); res = {}
for i, a in nodes.items():
    k = '%x' % i
    if k not in want: continue
    out = []; follow(a, set(), frozenset(), out)
    r = []
    for n, s in out:
        e = ['%x' % q(n + 0x18), named(s)]
        if e not in r and e[0] in D['moves'] and 'Slave' not in D['moves'][e[0]]['n']: r.append(e)
    if r: res[k] = r
sets, at = [], {}
for k in sorted(res):
    s = json.dumps(res[k])
    if s not in at: at[s] = len(sets); sets.append(res[k])
    res[k] = at[s]
json.dump({'version': 1, 'sets': sets, 'links': res}, open(sys.argv[1], 'w'), separators=(',', ':'), sort_keys=True)
print(len(res), 'of', len(want), 'links with moves,', len(sets), 'different,', os.path.getsize(sys.argv[1]) // 1024, 'KB', round(time.time() - t0), 's')

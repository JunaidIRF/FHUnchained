r"""linktree.py <move id> [...]: a loaded move's links with everything in them: target, window, condition tree (named fields that are set), events.
Read only. Linked graphs are opened one level (their entries). Needs the game in a match (FHLIVE_GAME = another folder) and q.py's registry."""
import os, re, struct, subprocess, sys
H = os.path.dirname(os.path.abspath(__file__)); R = os.path.join(H, '..', '..')
sys.path[:0] = [os.path.join(R, 'tests', 'live'), os.path.join(R, 'tools')]
import fhmem
M = fhmem.Game()
_lay = {}
def name(o):
    """class name of an engine object"""
    vt = M.q(o)
    f = M.q(vt + 56) if vt else 0
    b = M.rd(f, 8) if f else None
    if not b or b[:3] != b'\x48\x8d\x05': return '?'
    hdr = f + 7 + struct.unpack('<i', b[3:7])[0]
    s = M.rd(M.q(hdr + 0x40) or 0, 80)
    return s.split(b'\0')[0].decode('latin1') if s else '?'
def layout(c):
    if c not in _lay:
        o = subprocess.run([sys.executable, os.path.join(R, 'research', 'ghidra', 'q.py'), 'layout', c], capture_output=True, text=True, encoding='utf-8', errors='replace').stdout
        _lay[c] = [(int(m[1], 16), m[2], m[3]) for m in re.finditer(r'\+0x(\w+) type 0x(\w+)/\S+\s+(\S+)', o)]
    return _lay[c]
def fields(o, c, skip=0x18):
    out = []
    for off, t, n in layout(c):
        if off < skip and n != 'NOT': continue
        if t in ('19', '07'): v = M.d(o + off)
        elif t == '0a': v = round(M.f(o + off) or 0, 3)
        elif t == '00': v = (M.rd(o + off, 1) or b'\0')[0]
        elif t in ('12', '1c'):
            h = M.q(o + off); v = M.q(h) if h else 0; v = ('%x' % M.q(v + 0x18)) if v else 0
        else: continue
        if v: out.append('%s(+%x)=%s' % (n, off, v))
    return ' '.join(out)
def cond(o, ind):
    if not o: return
    c = name(o)
    print('%s%s %s' % (' ' * ind, c, fields(o, c)))
    if c == 'DecisionCompositeCondition':
        print('%s  op=%s' % (' ' * ind, M.d(o + 0x18)))
        for k in arr(o + 0x20): cond(k, ind + 3)
def arr(a):
    p, n = M.q(a), (M.d(a + 8) or 0) & 0x3FFF
    return [M.q(p + 8 * i) for i in range(n)] if p and n < 300 else []
def target(b):
    t = M.d(b + 0x40); n = M.q(b + 0x50)
    return 'type %s -> %s' % (t, '%s %x "%s"' % (name(n), M.q(n + 0x18) or 0, (M.rd(M.q(n + 8) or 0, 60) or b'').split(b'\0')[0].decode('latin1')) if n else None)
def link(b, ind):
    c = name(b); w = ''
    if c == 'DecisionClipBranching':
        t = M.q(b + 0x80); w = ' window %s %s-%s' % (M.d(t + 8), M.i(t + 0xC), M.i(t + 0x10)) if t else ''
    print('%s%s%s %s f78=%s' % (' ' * ind, c, w, target(b), (M.rd(b + 0x78, 2) or b'').hex()))
    cond(M.q(b + 0x38), ind + 3)
    for e in arr(b + 0x20): cn = name(e); print('%sEVENT %s %s' % (' ' * (ind + 3), cn, fields(e, cn, 8)))
def graph(g, ind, deep=1):
    print('%sGRAPH %s %x type %s' % (' ' * ind, name(g), M.q(g + 0x18) or 0, M.d(g + 0x30)))
    if 'Container' in name(g):
        for x in arr(g + 0x60):
            if name(x) == 'DecisionSubRootNode': x = M.q(x + 0x70)
            if x and 'Graph' in name(x): graph(x, ind + 3)
        return
    for b in arr(g + 0xB0):
        link(b, ind + 3)
        if deep and os.environ.get("DEEP"): 
            n = M.q(b + 0x50)
            if n and name(n) == 'DecisionGraphEntry':
                for x in arr(n + 0x60): link(x, ind + 9)
if __name__ == '__main__':
    ids = [int(a, 16) for a in sys.argv[1:] if a != '-g']; seen = set()
    for i, l in M.move_nodes(ids).items():
        a = l[0]
        if i in seen: continue
        seen.add(i)
        print('MOVE %x at %x type %s/%s' % (i, a, M.d(a + 0x3A0), M.d(a + 0x3A4)))
        for b in arr(a + 0x60):
            link(b, 2)
            n = M.q(b + 0x50)
            if n and '-g' in sys.argv and name(n) == 'DecisionRootLinkNode':
                g = M.q(M.q(n + 0x58)) if M.q(n + 0x58) else 0
                print('      link node: graph type %x, graph %s' % (M.d(n + 0x30), '%x' % M.q(g + 0x18) if g else 'by type'))
                if g: graph(g, 8)

r"""uef_dump.py <movie.uef> [<export name or char id> ...]: the game's UI movies (UEF = SWF tags with a UEF header)
as text: every exported item's frames (with their labels = the item's states), what each frame places where (depth,
character, name, x/y in stage pixels, scale, rotation, alpha / colour transform), and the characters it uses:
shapes (bounds, fill colours / bitmap fills), text boxes (bounds, font, size in px, colour, alignment, text), 9-slice
grids. Without names: the list of exports. Matrices compose down the tree only in what is printed per level.
    python uef_dump.py ..\genericlists.uef GenericLists_Bold_OptionSliderItem
Get a movie: forge.Forge(<archive>).read(entry) (uef_movies.txt lists archive + file id per movie)."""
import sys, struct

class Bits:
    def __init__(s, d, p): s.d, s.p, s.b = d, p, 0
    def u(s, n):
        v = 0
        for _ in range(n):
            byte = s.d[s.p]
            v = (v << 1) | ((byte >> (7 - s.b)) & 1)
            s.b += 1
            if s.b == 8: s.b = 0; s.p += 1
        return v
    def s(s_, n):
        v = s_.u(n)
        return v - (1 << n) if n and v & (1 << (n - 1)) else v
    def align(s):
        if s.b: s.b = 0; s.p += 1
        return s.p

def rect(d, p):
    b = Bits(d, p); n = b.u(5)
    x0, x1, y0, y1 = b.s(n), b.s(n), b.s(n), b.s(n)
    return (x0 / 20, y0 / 20, x1 / 20, y1 / 20), b.align()
def matrix(d, p):
    b = Bits(d, p); sx = sy = 1.0; r0 = r1 = 0.0
    if b.u(1): n = b.u(5); sx = b.s(n) / 65536; sy = b.s(n) / 65536
    if b.u(1): n = b.u(5); r0 = b.s(n) / 65536; r1 = b.s(n) / 65536
    n = b.u(5); tx = b.s(n) / 20; ty = b.s(n) / 20
    return (sx, sy, r0, r1, tx, ty), b.align()
def cxform(d, p, alpha=True):
    b = Bits(d, p); add = b.u(1); mul = b.u(1); n = b.u(4)
    m = [256] * 4; a = [0] * 4
    k = 4 if alpha else 3
    if mul: m = [b.s(n) for _ in range(k)] + ([256] if not alpha else [])
    if add: a = [b.s(n) for _ in range(k)] + ([0] if not alpha else [])
    return (m, a), b.align()
def cstr(d, p):
    z = d.index(b'\0', p); return d[p:z].decode('latin1'), z + 1

def tags(d, p, end):
    while p + 2 <= end:
        h = struct.unpack_from('<H', d, p)[0]; p += 2; code, ln = h >> 6, h & 0x3f
        if ln == 0x3f: ln = struct.unpack_from('<I', d, p)[0]; p += 4
        yield code, p, ln
        p += ln
        if code == 0: break

def fills(d, p, shape_ver):
    n = d[p]; p += 1
    if n == 0xff and shape_ver >= 2: n = struct.unpack_from('<H', d, p)[0]; p += 2
    out = []
    for _ in range(n):
        t = d[p]; p += 1
        if t == 0:
            if shape_ver >= 3: out.append('#%02x%02x%02x a%.2f' % (d[p], d[p + 1], d[p + 2], d[p + 3] / 255)); p += 4
            else: out.append('#%02x%02x%02x' % (d[p], d[p + 1], d[p + 2])); p += 3
        elif t in (0x10, 0x12, 0x13):
            _, p = matrix(d, p)
            g = d[p]; p += 1; cnt = g & 15; recs = []
            for _ in range(cnt):
                r = d[p]; p += 1
                if shape_ver >= 3: recs.append('%d:#%02x%02x%02x a%.2f' % (r, d[p], d[p + 1], d[p + 2], d[p + 3] / 255)); p += 4
                else: recs.append('%d:#%02x%02x%02x' % (r, d[p], d[p + 1], d[p + 2])); p += 3
            if t == 0x13: p += 2
            out.append('gradient(%s)' % ' '.join(recs))
        elif 0x40 <= t <= 0x43:
            bid = struct.unpack_from('<H', d, p)[0]; p += 2
            m, p = matrix(d, p)
            out.append('bitmap %d x%.3f,%.3f' % (bid, m[0], m[1]))
        else:
            out.append('fill type %x?' % t); break
    return out

class Movie:
    def __init__(s, d):
        s.d = d
        s.chars = {}      # id -> (kind, info)
        s.names = {}      # name -> id
        s.grid = {}       # id -> rect
        s.imports = {}    # id -> name (imported from another movie)
        nb = d[8] >> 3
        p = 8 + (5 + 4 * nb + 7) // 8 + 4
        s.scan(p, len(d))
    def scan(s, p, end):
        d = s.d
        for code, q, ln in tags(d, p, end):
            if code in (2, 22, 32, 83):
                cid = struct.unpack_from('<H', d, q)[0]
                r, r2 = rect(d, q + 2)
                if code == 83: _, r2 = rect(d, r2); r2 += 1
                ver = {2: 1, 22: 2, 32: 3, 83: 4}[code]
                try: f = fills(d, r2, ver)
                except Exception: f = ['?']
                s.chars[cid] = ('shape', 'bounds %s fills %s' % (fmt_rect(r), ', '.join(f)))
            elif code == 37:
                cid = struct.unpack_from('<H', d, q)[0]
                r, x = rect(d, q + 2)
                f1, f2 = d[x], d[x + 1]; x += 2
                info = 'bounds %s' % fmt_rect(r)
                if f1 & 1:   # HasFont
                    font = struct.unpack_from('<H', d, x)[0]; x += 2
                    if f2 & 0x80: fc, x = cstr(d, x); info += ' fontclass %s' % fc
                    h = struct.unpack_from('<H', d, x)[0]; x += 2
                    info += ' font %d size %.1f px' % (font, h / 20)
                elif f2 & 0x80:
                    fc, x = cstr(d, x); h = struct.unpack_from('<H', d, x)[0]; x += 2
                    info += ' fontclass %s size %.1f px' % (fc, h / 20)
                if f1 & 4: info += ' colour #%02x%02x%02x a%.2f' % (d[x], d[x + 1], d[x + 2], d[x + 3] / 255); x += 4
                if f1 & 2: x += 2   # max length
                if f2 & 0x20:
                    al = d[x]; info += ' align %s margins %d %d indent %d leading %d' % (
                        ['left', 'right', 'centre', 'justify'][al] if al < 4 else al, *struct.unpack_from('<HHhh', d, x + 1)); x += 9
                var, x = cstr(d, x)
                if var: info += ' var %s' % var
                if f1 & 0x80: t, x = cstr(d, x); info += ' text %r' % t[:80]
                s.chars[cid] = ('text', info)
            elif code == 11 or code == 33:
                cid = struct.unpack_from('<H', d, q)[0]
                r, _ = rect(d, q + 2)
                s.chars[cid] = ('static text', 'bounds %s' % fmt_rect(r))
            elif code == 39:
                cid, nf = struct.unpack_from('<HH', d, q)
                s.chars[cid] = ('sprite', (q + 4, q + ln, nf))
            elif code == 78:
                cid = struct.unpack_from('<H', d, q)[0]
                r, _ = rect(d, q + 2)
                s.grid[cid] = r
            elif code in (56, 76):
                n = struct.unpack_from('<H', d, q)[0]; x = q + 2
                for _ in range(n):
                    cid = struct.unpack_from('<H', d, x)[0]; nm, x = cstr(d, x + 2)
                    s.names[nm] = cid
            elif code in (57, 71):
                url, x = cstr(d, q)
                if code == 71: x += 2
                n = struct.unpack_from('<H', d, x)[0]; x += 2
                for _ in range(n):
                    cid = struct.unpack_from('<H', d, x)[0]; nm, x = cstr(d, x + 2)
                    s.imports[cid] = '%s (from %s)' % (nm, url)
            elif code == 246:   # UEF external image: id, width, height, texture name ("0x<id>", a game MapSpec/Map)
                cid, w, h = struct.unpack_from('<HHH', d, q)
                nm, _ = cstr(d, q + 6)
                s.chars[cid] = ('image', '%dx%d %s' % (w, h, nm))
            elif code == 10 or code == 48 or code == 75:
                cid = struct.unpack_from('<H', d, q)[0]
                s.chars.setdefault(cid, ('font', ''))
    def label(s, cid):
        for n, i in s.names.items():
            if i == cid: return n
        return s.imports.get(cid, '')
    def dump(s, cid, indent='', seen=None, depth=0):
        seen = seen if seen is not None else set()
        kind, info = s.chars.get(cid, ('import' if cid in s.imports else '?', s.imports.get(cid, '')))
        g = ('  9-slice %s' % fmt_rect(s.grid[cid])) if cid in s.grid else ''
        nm = s.label(cid)
        if kind != 'sprite':
            print('%s#%d %s%s %s%s' % (indent, cid, kind, (' "%s"' % nm) if nm else '', info, g)); return
        a, b, nf = info
        print('%s#%d sprite%s, %d frames%s' % (indent, cid, (' "%s"' % nm) if nm else '', nf, g))
        if cid in seen or depth > 6: print(indent + '  (shown above)'); return
        seen.add(cid)
        d = s.d; frame = 1; used = []
        for code, q, ln in tags(d, a, b):
            if code == 1: frame += 1
            elif code == 43:
                lab, _ = cstr(d, q); print('%s  frame %d label "%s"' % (indent, frame, lab))
            elif code in (26, 70):
                f = d[q]; x = q + 1; f2 = 0
                if code == 70: f2 = d[x]; x += 1
                dep = struct.unpack_from('<H', d, x)[0]; x += 2
                parts = ['frame %d depth %d' % (frame, dep)]
                if code == 70 and f2 & 8: cls, x = cstr(d, x); parts.append('class %s' % cls)
                if f & 2:
                    ch = struct.unpack_from('<H', d, x)[0]; x += 2; parts.append('char #%d%s' % (ch, (' "%s"' % s.label(ch)) if s.label(ch) else ''))
                    used.append(ch)
                else: parts.append('(move)')
                if f & 4:
                    m, x = matrix(d, x)
                    parts.append('at %.1f,%.1f' % (m[4], m[5]))
                    if (m[0], m[1]) != (1.0, 1.0): parts.append('scale %.3f,%.3f' % (m[0], m[1]))
                    if m[2] or m[3]: parts.append('rot %.3f,%.3f' % (m[2], m[3]))
                if f & 8:
                    c, x = cxform(d, x)
                    mul, add = c
                    if mul != [256] * 4: parts.append('mult %s' % ','.join('%.2f' % (v / 256) for v in mul))
                    if add != [0] * 4: parts.append('add %s' % ','.join(str(v) for v in add))
                if f & 16: x += 2
                if f & 32: nm2, x = cstr(d, x); parts.append('name %s' % nm2)
                if f & 64: x += 2
                print(indent + '  ' + ' '.join(parts))
            elif code == 28:
                print('%s  frame %d remove depth %d' % (indent, frame, struct.unpack_from('<H', d, q)[0]))
        for ch in dict.fromkeys(used):
            s.dump(ch, indent + '    ', seen, depth + 1)

def fmt_rect(r): return '(%.1f,%.1f)-(%.1f,%.1f) %.1fx%.1f' % (r[0], r[1], r[2], r[3], r[2] - r[0], r[3] - r[1])

if __name__ == '__main__':
    mv = Movie(open(sys.argv[1], 'rb').read())
    if len(sys.argv) < 3:
        for n, i in sorted(mv.names.items()): print('#%d %s (%s)' % (i, n, mv.chars.get(i, ('?',))[0]))
        sys.exit()
    for a in sys.argv[2:]:
        cid = int(a) if a.isdigit() else mv.names.get(a)
        if cid is None: print('no export', a); continue
        print('=' * 20, a); mv.dump(cid)

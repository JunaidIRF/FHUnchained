"""sound_packages.py: reads SoundPackages\\*.pck, the game's Wwise packages. Such a file is only a list: [magic u64][u32 size][Oodle: u32 count, then pieces], a piece is { u64 0, u32 size, u32 packed } = the next
packed bytes of the file itself, or { u64 id, u32 size } = an entry of a *_sound.forge archive. All pieces one after the other are the AKPK package with its banks and sounds (wem).
As a program: writes out\\package_events.tsv (event, bank, package, seconds of its longest sound): the banks of the first heroes' voices are only in here. About a minute."""
import collections, ctypes, glob, os, struct, sys
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import forge
def unpack(b, size):
    out = ctypes.create_string_buffer(size)
    return out.raw if forge.oodle().OodleLZ_Decompress(b, len(b), out, size, 1, 0, 0, None, 0, None, None, None, 0, 3) == size else None
INDEX = {}
def index():
    if not INDEX:
        for f in glob.glob(os.path.join(paths.GAME, '*_sound.forge')):
            g = forge.Forge(f)
            for e in g.entries: INDEX[e[1]] = (g, e)
    return INDEX
class Package:
    def __init__(self, path):
        self.d = open(path, 'rb').read(); self.name = os.path.basename(path)
        size = struct.unpack_from('<I', self.d, 8)[0]; head = self.d[12:12 + size]; n = struct.unpack_from('<I', unpack(head, 0x40000))[0]
        t = None
        for k in range((4 + n * 16) // 0x4000 + 1, 0, -1):          # its own size is not written anywhere: the largest that unpacks, and the pieces have to fit
            t = unpack(head, k * 0x4000)
            if t: break
        last = next((x for x in range(0x3ffc, 0, -4) if unpack(head, len(t) + x)), 0); t = unpack(head, len(t) + last) if last else t
        self.pieces, self.at, at, p, own = [], [], 0, 4, 12 + size
        for _ in range(n):
            key, raw = struct.unpack_from('<QI', t, p); p += 12
            if key: self.pieces.append((key, raw, 0))
            else: packed = struct.unpack_from('<I', t, p)[0]; p += 4; self.pieces.append((0, raw, (own, packed))); own += packed
            self.at.append(at); at += raw
        self.size, self.cache = at, {}
        h = self.read(0, self.pieces[0][1]); f = struct.unpack_from('<7I', h, 4); q = 32 + f[3]; lut = []
        for size in f[4:6]: k = struct.unpack_from('<I', h, q)[0]; lut.append([struct.unpack_from('<5I', h, q + 4 + 20 * i) for i in range(k)]); q += size
        self.banks, self.sounds = lut
        self.place = {i: (m * s, z) for i, m, z, s, _ in self.sounds}
    def piece(self, i):
        if i not in self.cache:
            key, raw, own = self.pieces[i]
            if key: g, e = index()[key]; b = g.read(e)
            else: b = self.d[own[0]:own[0] + own[1]]; b = b if own[1] == raw and b[:1] != b'\x8c' else unpack(b, raw) or b
            if len(self.cache) > 64: self.cache.clear()
            self.cache[i] = b
        return self.cache[i]
    def read(self, at, n):
        import bisect
        i = bisect.bisect_right(self.at, at) - 1; out = b''
        while len(out) < n and i < len(self.pieces):
            b = self.piece(i); o = at + len(out) - self.at[i]; out += b[o:o + n - len(out)]; i += 1
        return out
def parts(b):
    p, r = 0, {}
    while p + 8 <= len(b):
        tag, size = b[p:p + 4], struct.unpack_from('<I', b, p + 4)[0]; r[tag] = b[p + 8:p + 8 + size]; p += 8 + size
    return r
def objects(hirc):
    q, r = 4, {}
    for _ in range(struct.unpack_from('<I', hirc)[0]):
        kind, size, oid = struct.unpack_from('<BII', hirc, q); r[oid] = (kind, hirc[q + 9:q + 5 + size]); q += 5 + size
    return r
def sounds_of(o, event):                     # the wem ids an event can play: event -> actions -> a sound, or a container and what is in it (a child names its parent)
    got, seen, todo = [], set(), []
    b = o[event][1]; todo = [struct.unpack_from('<I', o[a][1], 2)[0] for a in struct.unpack_from('<%dI' % b[0], b, 1) if a in o and o[a][1][1] == 4]          # action type 0x04xx = play
    while todo:
        i = todo.pop()
        if i in seen or i not in o: continue
        seen.add(i); kind, b = o[i]
        if kind == 2: got.append(struct.unpack_from('<I', b, 5)[0]); continue
        if kind in (5, 6, 7, 9):
            me = struct.pack('<I', i)
            for p in range(len(b) - 3):
                c = struct.unpack_from('<I', b, p)[0]
                if c in o and c not in seen and o[c][0] in (2, 5, 6, 7, 9) and me in o[c][1][:80]: todo.append(c)
    return got
def seconds(w):                              # of a wem (its first 128 bytes): Wwise Vorbis has the number of samples in its format
    p = w.find(b'fmt ')
    if p < 0: return 0
    f = w[p + 8:]; tag, ch, rate = struct.unpack_from('<HHI', f)
    return struct.unpack_from('<I', f, 24)[0] / rate if tag == 0xffff and rate else 0
def events(package, others=()):               # a bank's sounds are in its own package, in the bank itself, or (what is the same in every language) in one of the sfx packages
    for i, m, z, s, _ in package.banks:
        h = parts(package.read(m * s, z)); o = objects(h[b'HIRC']) if b'HIRC' in h else {}
        inside = {a: (x, n) for a, x, n in struct.iter_unpack('<III', h.get(b'DIDX', b''))}
        for e, (kind, _) in o.items():
            if kind != 4: continue
            t = []
            for w in sounds_of(o, e):
                q = next((q for q in (package, *others) if w in q.place), None)
                if q: at, n = q.place[w]; t.append(seconds(q.read(at, min(n, 128))))
                elif w in inside: x, n = inside[w]; t.append(seconds(h[b'DATA'][x:x + 128]))
            yield e, i, t
if __name__ == '__main__':
    with open(os.path.join(paths.OUT, 'package_events.tsv'), 'w') as f:
        all_ = [Package(x) for x in sorted(glob.glob(os.path.join(paths.GAME, 'SoundPackages', '*.pck')))]
        for p in all_:
            if '_vo_' not in p.name: continue
            n = 0
            for e, bank, t in events(p, [q for q in all_ if q is not p]): f.write('%d\t%d\t%s\t%s\n' % (e, bank, p.name, ' '.join('%.2f' % x for x in t))); n += 1
            print(p.name, len(p.banks), 'banks', len(p.sounds), 'sounds', n, 'events')

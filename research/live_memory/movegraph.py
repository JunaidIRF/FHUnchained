# python movegraph.py <pid> <movedb.json> <hero name|*> <out.txt> [move name filter|''] [names.json]
# Live dump of a hero's loaded moves for step 3: links to other moves (DecisionClipBranching: target, timing,
# condition classes), clip events (class, frame), defense/movement phases, clip tags (tag, timing). Raw words
# are printed too, to learn the units.
import ctypes, sys, struct, json, collections
from ctypes import wintypes as W
pid = int(sys.argv[1]); db = json.load(open(sys.argv[2], encoding='utf-8')); hero = sys.argv[3]; outp = sys.argv[4]
flt = sys.argv[5] if len(sys.argv) > 5 else ''
names = json.load(open(sys.argv[6], encoding='utf-8')) if len(sys.argv) > 6 else {}   # id -> name of link nodes / graphs (from marks.pkl)
k = ctypes.WinDLL('kernel32'); k.OpenProcess.restype = W.HANDLE
h = k.OpenProcess(0x0410, False, pid)
mods = (ctypes.c_void_p * 1024)(); need = W.DWORD()
ctypes.WinDLL('psapi').EnumProcessModulesEx(h, mods, ctypes.sizeof(mods), ctypes.byref(need), 3); B = mods[0]
VT = B + 0x33d4a20
class MBI(ctypes.Structure):
    _fields_ = [('BaseAddress', ctypes.c_void_p), ('AllocationBase', ctypes.c_void_p), ('AllocationProtect', W.DWORD), ('PartitionId', W.WORD),
                ('RegionSize', ctypes.c_size_t), ('State', W.DWORD), ('Protect', W.DWORD), ('Type', W.DWORD)]
k.VirtualQueryEx.argtypes = [W.HANDLE, ctypes.c_void_p, ctypes.POINTER(MBI), ctypes.c_size_t]
def rd(a, n):
    b = ctypes.create_string_buffer(n); r = ctypes.c_size_t()
    if not a or a < 0x10000 or a > 0x7fffffffffff or not k.ReadProcessMemory(h, ctypes.c_void_p(a), b, n, ctypes.byref(r)) or r.value < n: return None
    return b.raw
def q(a):
    b = rd(a, 8); return struct.unpack('<Q', b)[0] if b else 0
def i32(a):
    b = rd(a, 4); return struct.unpack('<i', b)[0] if b else 0
_c = {}
def cls(p):
    vt = q(p) if p else 0
    if not vt: return None
    if vt in _c: return _c[vt]
    name = None
    if B <= vt < B + 0x6000000:
        f = q(vt + 56); code = rd(f, 8) if f else None
        if code and code[:3] == bytes([0x48, 0x8d, 0x05]) and code[7] == 0xc3:
            hdr = f + 7 + struct.unpack('<i', code[3:7])[0]
            s = rd(q(hdr + 0x40), 96)
            if s:
                s = s.split(bytes(1))[0]
                if s and all(33 <= c < 127 for c in s): name = s.decode()
    _c[vt] = name; return name
def arr(p, off):
    a = q(p + off); n = i32(p + off + 8) & 0x3FFF
    return [q(a + 8 * i) for i in range(n)] if a and 0 < n < 500 else []
def words(p, n):
    b = rd(p, n); return ' '.join('%08x' % x for x in struct.unpack('<%dI' % (n // 4), b)) if b else '?'
mv = db['moves']; ab = db['abilities']
if hero == '*': mine = None                  # every loaded move
else: mine = set([x for x in db['heroes'] if x['name'] == hero][0]['own'])
pat = struct.pack('<Q', VT); a = 0x10000; m = MBI(); nodes = {}
while a < 0x7fffffffffff and k.VirtualQueryEx(h, ctypes.c_void_p(a), ctypes.byref(m), ctypes.sizeof(m)):
    base = m.BaseAddress or 0; size = m.RegionSize
    if m.State == 0x1000 and (m.Protect & 0x04) and not (m.Protect & 0x100) and m.Type != 0x1000000:
        off = 0
        while off < size:
            n = min(size - off, 64 << 20); raw = rd(base + off, n)
            if raw:
                i = raw.find(pat)
                while i >= 0:
                    if (base + off + i) % 8 == 0:
                        nid = '%x' % struct.unpack_from('<Q', raw, i + 0x18)[0] if i + 0x20 <= len(raw) else None
                        if nid: nodes.setdefault(nid, base + off + i)
                    i = raw.find(pat, i + 1)
            off += n
    a = base + size
def nm(p):
    if not p: return '-'
    c = cls(p)
    if c == 'ActorFightDecisionClipNode':
        i = '%x' % q(p + 0x18); return mv.get(i, {}).get('n', '?') + '[' + i + ']'
    i = '%x' % q(p + 0x18)
    if i in names: return '"%s"[%s]' % (names[i], i)
    return '%s@%x' % (c, p)
out = []
cnt = 0
for nid in sorted(nodes if mine is None else mine, key=lambda x: (mv.get(x, {}).get('g', '?'), mv.get(x, {}).get('n', '?'), x)):
    if nid not in nodes or (flt and flt not in mv.get(nid, {}).get('n', '?')): continue
    p = nodes[nid]; cnt += 1
    a_ = mv.get(nid, {}).get('a')
    out.append('\n### %s  (graph %s, id %s, ability %s)' % (mv.get(nid, {}).get('n', '?'), mv.get(nid, {}).get('g', '?'), nid, ab.get(a_, {}).get('n', '-')))
    out.append('  node+0x2d0 %s | +0x2f0 %d | flags310 %s | +0x398 %d +0x48c %d' % (words(p + 0x2d0, 8), i32(p + 0x2f0), rd(p + 0x310, 7).hex(), i32(p + 0x398), i32(p + 0x48c)))
    for b in arr(p, 0x60):
        t = q(b + 0x80)
        conds = [cls(c) for c in arr(b, 0x38)]
        ev = [cls(e) for e in arr(b, 0x20)]
        out.append('  LINK -> %s | timing %s: %s | cond %s | events %s | tgtType %d | +0x90 %s' % (
            nm(q(b + 0x50)), cls(t), words(t + 8, 0x20) if t else '-', conds, ev, i32(b + 0x40), rd(b + 0x90, 2).hex()))
    for e in arr(p, 0x2d8) + arr(p, 0x368):
        c = cls(e)
        extra = ''
        if c == 'ActorCapabilityClipEvent':
            cmd = q(e + 0x20)
            mods_ = arr(cmd, 0x20) if cmd else []
            extra = ' cmd %s %s mods %s' % (cls(cmd), words(cmd + 8, 0x10) if cmd else '', [(cls(x), words(x + 8, 0x20)) for x in mods_][:6])
        elif c == 'ActorAbilityClipEvent':
            extra = ' ability %s' % ab.get('%x' % q(q(e + 0x20) + 0x18), {}).get('n', '?') if q(e + 0x20) else ''
        out.append('  EVENT %s frame %d | %s%s' % (c, i32(e + 8), words(e, 0x20), extra))
    for ph in arr(p, 0x3e0):
        out.append('  DEFPHASE %s | %s' % (cls(ph), words(ph, 0x28)))
    for ph in arr(p, 0x380):
        out.append('  MOVEPHASE %s | %s' % (cls(ph), words(ph, 0x18)))
    for tg in arr(p, 0x418):
        t = q(tg + 0x28)
        out.append('  TAG %d timing %s %s | data %s' % (i32(tg + 0x20), cls(t), words(t + 8, 0x18) if t else '-', cls(q(tg + 0x30))))
open(outp, 'w', encoding='utf-8').write('\n'.join(out) + '\n')
print(cnt, 'loaded moves of', hero, '->', outp)

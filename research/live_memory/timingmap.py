# python timingmap.py <pid> <move id hex>... : every timed part of a loaded move, with its owner check
# (for the speed edit, 2026-12-08). Arrays: +0x60 links (DecisionClipBranching -> +0x80 timing), +0x2D8/+0x368
# clip events (Frame +0x8, owner +0x18), +0x2F8 cosmetic timings and +0x418 clip tags (-> +0x28 timing; DecisionTiming
# +0xC start, +0x10 end, owner +0x18), +0x320/+0x338 welder phases, +0x350 feedback timings, +0x380 movement,
# +0x3E0 defense, +0x3F8 physics phases (DecisionClipPhase: owner +0x8, duration +0x10); welder phase +0x60 ->
# AmoAnimationSettings (+0x4 sync time s, +0x8 sync frame).
import ctypes, sys, struct
from ctypes import wintypes as W
pid = int(sys.argv[1]); want = {int(x, 16) for x in sys.argv[2:]}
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
def u(a):
    b = rd(a, 4); return struct.unpack('<I', b)[0] if b else None
def cls(p):
    vt = q(p)
    if not (B <= vt < B + 0x6000000): return None
    f = q(vt + 56); c = rd(f, 8)
    if c and c[:3] == bytes([0x48, 0x8d, 0x05]) and c[7] == 0xc3:
        hdr = f + 7 + struct.unpack('<i', c[3:7])[0]; s = rd(q(hdr + 0x40), 80)
        if s: return s.split(bytes(1))[0].decode('latin1') + '@hdr%x' % (hdr - B + 0x140000000)
def arr(p, off):
    a = q(p + off); n = (u(p + off + 8) or 0) & 0x3FFF
    return [q(a + 8 * i) for i in range(n)] if a and n < 300 else []
a = 0x10000; m = MBI(); nodes = {}
pat = struct.pack('<Q', VT)
while a < 0x7fffffffffff and k.VirtualQueryEx(h, ctypes.c_void_p(a), ctypes.byref(m), ctypes.sizeof(m)):
    base = m.BaseAddress or 0; size = m.RegionSize
    if m.State == 0x1000 and (m.Protect & 0x04) and not (m.Protect & 0x100) and m.Type != 0x1000000:
        off = 0
        while off < size:
            n = min(size - off, 64 << 20); raw = rd(base + off, n)
            if raw:
                i = raw.find(pat)
                while i >= 0:
                    if i % 8 == 0 and i + 0x20 <= len(raw) and struct.unpack_from('<Q', raw, i + 0x18)[0] in want: nodes.setdefault(struct.unpack_from('<Q', raw, i + 0x18)[0], base + off + i)
                    i = raw.find(pat, i + 1)
            off += n
    a = base + size
for nid, nd in nodes.items():
    print('== move %x node %x length %d' % (nid, nd, u(nd + 0x2f0)))
    for b in arr(nd, 0x60):
        t = q(b + 0x80)
        print('  link    %-40s timing %-40s own %s start %s end %s' % (cls(b), cls(t) if t else '-', q(t + 0x18) == nd if t else '-', u(t + 0xc) if t else '', u(t + 0x10) if t else ''))
    for off in (0x2d8, 0x368):
        for e in arr(nd, off): print('  event+%x %-40s own %s frame %s' % (off, cls(e), q(e + 0x18) == nd, u(e + 8)))
    for off in (0x2f8,):
        for t in arr(nd, off): print('  cosm    %-40s own %s start %s end %s' % (cls(t), q(t + 0x18) == nd, u(t + 0xc), u(t + 0x10)))
    for tg in arr(nd, 0x418):
        t = q(tg + 0x28)
        if t: print('  tag     %-40s own %s start %s end %s (tag %d)' % (cls(t), q(t + 0x18) == nd, u(t + 0xc), u(t + 0x10), u(tg + 0x20)))
    for off in (0x320, 0x338, 0x350, 0x380, 0x3e0, 0x3f8):
        for ph in arr(nd, off):
            extra = ''
            if off in (0x320, 0x338):
                am = q(ph + 0x60)
                if am: extra = ' amo sync %.3fs frame %s' % (struct.unpack('<f', rd(am + 4, 4))[0], u(am + 8))
            print('  ph+%x  %-40s own8 %s own18 %s +0x10 %s%s' % (off, cls(ph), q(ph + 8) == nd, q(ph + 0x18) == nd, u(ph + 0x10), extra))

# python branchdump.py <pid> <move id> [...]   (read only) a loaded move node's link list (+0x60 array, +0x68 count|flags)
# and every DecisionClipBranching in it: condition +0x38, TargetType +0x40, target handle +0x48 (-> node id), +0x50,
# +0x58, bools +0x78/+0x79, Timing +0x80 (start +0xC, end +0x10, owner +0x18, DelayType +0x20), +0x88, bools +0x90.
# Used for adding links (research/findings/adding_links.md).
import ctypes, sys, struct
from ctypes import wintypes as W
pid = int(sys.argv[1]); ids = [int(x, 16) for x in sys.argv[2:]]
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
    return b.raw if a and k.ReadProcessMemory(h, ctypes.c_void_p(a), b, n, ctypes.byref(r)) and r.value == n else None
def q(a):
    b = rd(a, 8); return struct.unpack('<Q', b)[0] if b else 0
nodes = {i: [] for i in ids}; a = 0x10000; m = MBI(); pat = struct.pack('<Q', VT)
while a < 0x7fffffffffff and k.VirtualQueryEx(h, ctypes.c_void_p(a), ctypes.byref(m), ctypes.sizeof(m)):
    base = m.BaseAddress or 0; size = m.RegionSize
    if m.State == 0x1000 and (m.Protect & 0x04) and not (m.Protect & 0x100) and m.Type != 0x1000000:
        off = 0
        while off < size:
            n = min(size - off, 64 << 20); raw = rd(base + off, n)
            if raw:
                i = raw.find(pat)
                while i >= 0:
                    if i % 8 == 0 and i + 0x20 <= len(raw):
                        nid = struct.unpack_from('<Q', raw, i + 0x18)[0]
                        if nid in nodes: nodes[nid].append(base + off + i)
                    i = raw.find(pat, i + 1)
            off += n
    a = base + size
d32 = lambda a: (struct.unpack('<I', rd(a, 4))[0] if rd(a, 4) else None)
def nid(p):
    return q(p + 0x18) if p and q(p) == VT else (q(p + 0x18) if p else 0)
for i in ids:
    for nd in nodes[i][:1]:
        arr = q(nd + 0x60); raw = d32(nd + 0x68)
        print('%x node %x links arr %x +0x68 %08x (count %d, flags %x) len %d' % (i, nd, arr, raw, raw & 0x3FFF, raw >> 14, d32(nd + 0x2F0)))
        for j in range(min(raw & 0x3FFF, 64)):
            b = q(arr + 8 * j); t = q(b + 0x80); hd = q(b + 0x48); tobj = q(hd) if hd else 0
            print('  [%d] br %x vt+%x cond %x type %s tgt h %x obj %x id %x | 50 %x 58 %x b78 %02x%02x | tim %x %d-%d own %s delay %s | 88 %s b90 %02x%02x' % (
                j, b, q(b) - B, q(b + 0x38), d32(b + 0x40), hd, tobj, q(tobj + 0x18) if tobj else 0, q(b + 0x50), q(b + 0x58),
                rd(b + 0x78, 1)[0], rd(b + 0x79, 1)[0], t, d32(t + 0xC) or 0, d32(t + 0x10) or 0,
                'node' if q(t + 0x18) == nd else '%x' % q(t + 0x18), d32(t + 0x20), 'node' if q(b + 0x88) == nd else '%x' % q(b + 0x88),
                rd(b + 0x90, 1)[0], rd(b + 0x91, 1)[0]))

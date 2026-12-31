# python nodemap.py <pid> <move id hex> [depth]: layout of a loaded move node by RTTI: every pointer slot of the
# node, what class it points to (class name via vtable slot 7), and arrays (ptr + count) of objects
import ctypes, sys, struct
from ctypes import wintypes as W
pid = int(sys.argv[1]); want = int(sys.argv[2], 16); depth = int(sys.argv[3]) if len(sys.argv) > 3 else 1
k = ctypes.WinDLL('kernel32'); k.OpenProcess.restype = W.HANDLE
h = k.OpenProcess(0x0410, False, pid)
mods = (ctypes.c_void_p * 1024)(); need = W.DWORD()
ctypes.WinDLL('psapi').EnumProcessModulesEx(h, mods, ctypes.sizeof(mods), ctypes.byref(need), 3); B = mods[0]
VT_NODE = B + 0x33d4a20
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
def d(a):
    b = rd(a, 4); return struct.unpack('<I', b)[0] if b else 0
_rt = {}
def rtti(vt):
    """class name of a vtable: no RTTI in this build; slot 7 of every engine object's vtable is
    'lea rax,[class header]; ret', and the class record (name pointer first) is at header + 0x40"""
    if vt in _rt: return _rt[vt]
    name = None
    if B <= vt < B + 0x6000000:
        f = q(vt + 7 * 8)
        code = rd(f, 8) if f else None
        if code and code[:3] == bytes([0x48, 0x8d, 0x05]) and code[7:8] == bytes([0xc3]):
            hdr = f + 7 + struct.unpack('<i', code[3:7])[0]
            s = rd(q(hdr + 0x40), 96)
            if s:
                s = s.split(bytes(1))[0]
                if s and all(33 <= c < 127 for c in s): name = s.decode()
    _rt[vt] = name
    return name
def objname(p):
    vt = q(p)
    return rtti(vt) if vt else None
# find the node
pat = struct.pack('<Q', VT_NODE); a = 0x10000; m = MBI(); node = None
while node is None and a < 0x7fffffffffff and k.VirtualQueryEx(h, ctypes.c_void_p(a), ctypes.byref(m), ctypes.sizeof(m)):
    base = m.BaseAddress or 0; size = m.RegionSize
    if m.State == 0x1000 and (m.Protect & 0x04) and not (m.Protect & 0x100) and m.Type != 0x1000000:
        off = 0
        while off < size and node is None:
            n = min(size - off, 64 << 20); raw = rd(base + off, n)
            if raw:
                i = raw.find(pat)
                while i >= 0:
                    if (base + off + i) % 8 == 0 and q(base + off + i + 0x18) == want: node = base + off + i; break
                    i = raw.find(pat, i + 1)
            off += n
    a = base + size
if node is None: sys.exit('move %x not loaded' % want)
print('node %#x %s' % (node, rtti(VT_NODE)))
def dump(obj, size, ind, lvl):
    raw = rd(obj, size)
    if not raw: return
    for off in range(8, size, 8):
        v = struct.unpack_from('<Q', raw, off)[0]
        if not (0x10000 < v < 0x7fffffffffff) or v % 8: continue
        nm = objname(v)
        cnt = struct.unpack_from('<I', raw, off + 8)[0] & 0x3FFF if off + 12 <= size else 0
        if nm:
            print('%s+%#05x -> %s' % (ind, off, nm))
            if lvl < depth: dump(v, 0x80, ind + '    ', lvl + 1)
        elif 0 < cnt < 200:
            el = [objname(q(v + 8 * i)) for i in range(min(cnt, 64))]
            if any(el):
                from collections import Counter
                print('%s+%#05x -> array[%d] of %s' % (ind, off, cnt, dict(Counter(x for x in el))))
                if lvl < depth:
                    for i in range(min(cnt, 6)):
                        print('%s    [%d] %#x %s' % (ind, i, q(v + 8 * i), el[i]))
                        dump(q(v + 8 * i), 0x80, ind + '        ', lvl + 1)
dump(node, 0x4C8, '  ', 0)

# python fields.py <pid> <ClassName> ... : a class's fields WITH their byte offsets, read from the running game's type
# registry (some field tables are filled at startup, so the live process is read). Field entry (0x28 bytes):
#   +0 flags, +4 crc32(name without m_), +8 class id of the field's type, +0x10 u32: low 16 = type code,
#   high 16 = byte offset * 4 (e.g. ActorFightDecisionClipNode AttackRange -> 0x430).
# Type codes seen: 0x00 bool, 0x07 u8, 0x0a float, 0x12 handle, 0x13 conditional object, 0x14 array (of type in +0xC),
#   0x19 enum, 0x1c object, ... The class header (= record - 0x40) is also what vtable slot 7 of an object returns.
import ctypes, struct, sys, zlib, re, os
from ctypes import wintypes as W
import pefile
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import crcnames
EXE = paths.EXE
pe = pefile.PE(EXE, fast_load=True); IB = pe.OPTIONAL_HEADER.ImageBase
H = crcnames.names()
img = open(EXE, 'rb').read()
data = [s for s in pe.sections if s.Name.startswith(b'.data')][0]
dd = data.get_data(); dva = IB + data.VirtualAddress
pid = int(sys.argv[1])
k = ctypes.WinDLL('kernel32'); k.OpenProcess.restype = W.HANDLE
h = k.OpenProcess(0x0410, False, pid)
mods = (ctypes.c_void_p * 1024)(); need = W.DWORD()
ctypes.WinDLL('psapi').EnumProcessModulesEx(h, mods, ctypes.sizeof(mods), ctypes.byref(need), 3); B = mods[0]
def rdl(va, n):                       # live read at an image VA (0x14xxxxxxx)
    a = B + (va - IB) if IB <= va < IB + 0x10000000 else va
    b = ctypes.create_string_buffer(n); r = ctypes.c_size_t()
    if not k.ReadProcessMemory(h, ctypes.c_void_p(a), b, n, ctypes.byref(r)) or r.value < n: return None
    return b.raw
def record(name):
    cid = zlib.crc32(name.encode())
    for mm in re.finditer(b'\x00' + re.escape(name.encode()) + b'\x00', img):
        try: sva = pe.get_rva_from_offset(mm.start() + 1) + IB
        except Exception: continue
        pat = struct.pack('<Q', sva); i = dd.find(pat)
        while i >= 0:
            nxt = struct.unpack_from('<Q', dd, i + 8)[0]
            if nxt & 0xffffffff == cid or nxt >> 32 == cid: return dva + i, cid
            i = dd.find(pat, i + 1)
    return None, cid
for name in sys.argv[2:]:
    rec, cid = record(name)
    if not rec: print(name, 'record not found'); continue
    raw = rdl(rec - 0x40, 0x60)
    tab, cnt = struct.unpack_from('<QQ', raw, 0)
    nxt = struct.unpack_from('<Q', raw, 0x48)[0]; size = struct.unpack_from('<I', raw, 0x50)[0]
    parent = (nxt & 0xffffffff) if nxt >> 32 == cid else nxt >> 32
    print(f'== {name} {cid:#010x} parent {H.get(parent, hex(parent))} size {size:#x} fields {cnt}')
    if not (0 < cnt < 400): continue
    t = rdl(tab, 0x28 * cnt) if tab else None
    if not t: print('   (no field table)'); continue
    rows = []
    for i in range(cnt):
        e = t[0x28 * i:0x28 * i + 0x28]
        fl, crc, tid, sub, w = struct.unpack_from('<IIIII', e, 0)
        rows.append(((w >> 16) // 4, w & 0xffff, crc, tid, sub >> 16))
    for off, ty, crc, tid, sub in sorted(rows):
        print(f'   +{off:#05x} type {ty:#04x}{"/" + hex(sub) if sub else "":7s} {H.get(crc, "?" + hex(crc)):36s} {H.get(tid, hex(tid)) if tid else ""}')

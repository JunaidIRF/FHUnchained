# python regdump.py <pid> <out.txt> : the whole type registry of the running game: every class record in .data
# (name ptr, id|parent, size; header with the field table at record-0x40) with its fields and byte offsets
# (field entry format: see fields.py). Text output, one class per block, sorted by name. Grep it for a field
# name, a type (e.g. an enum like ActorAttackSpeedModifier) or an offset.
import ctypes, struct, sys, zlib, os
from ctypes import wintypes as W
import pefile
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import crcnames
EXE = paths.EXE
pe = pefile.PE(EXE, fast_load=True); IB = pe.OPTIONAL_HEADER.ImageBase
H = crcnames.names()
pid = int(sys.argv[1]); out = sys.argv[2]
k = ctypes.WinDLL('kernel32'); k.OpenProcess.restype = W.HANDLE
h = k.OpenProcess(0x0410, False, pid)
mods = (ctypes.c_void_p * 1024)(); need = W.DWORD()
ctypes.WinDLL('psapi').EnumProcessModulesEx(h, mods, ctypes.sizeof(mods), ctypes.byref(need), 3); B = mods[0]
def rdl(va, n):
    a = B + (va - IB) if IB <= va < IB + 0x10000000 else va
    b = ctypes.create_string_buffer(n); r = ctypes.c_size_t()
    if not k.ReadProcessMemory(h, ctypes.c_void_p(a), b, n, ctypes.byref(r)) or r.value < n: return None
    return b.raw
secs = {s.Name.rstrip(b'\0'): s for s in pe.sections}
data = [s for s in pe.sections if s.Name.startswith(b'.data')][0]
dva = IB + data.VirtualAddress
dd = rdl(dva, data.Misc_VirtualSize) or data.get_data()      # live .data (tables filled at startup)
lo_img, hi_img = IB, IB + pe.OPTIONAL_HEADER.SizeOfImage
img_bytes = {}
def cstr(va):
    b = rdl(va, 96)
    if not b: return None
    s = b.split(b'\0')[0]
    return s.decode('latin1') if s and all(33 <= c < 127 for c in s) else None
recs = []
for i in range(0x40, len(dd) - 0x18, 8):
    p, nxt = struct.unpack_from('<QQ', dd, i)
    if B <= p < B + (hi_img - lo_img): p = p - B + IB              # live .data: pointers are relocated (ASLR)
    if not (lo_img <= p < hi_img): continue
    lo, hi = nxt & 0xffffffff, nxt >> 32
    if not lo and not hi: continue
    s = cstr(p)
    if not s or len(s) > 90: continue
    cid = zlib.crc32(s.encode())
    if cid != lo and cid != hi: continue
    parent = hi if cid == lo else lo
    size = struct.unpack_from('<I', dd, i + 0x10)[0]
    tab, cnt = struct.unpack_from('<QQ', dd, i - 0x40)
    recs.append((s, cid, parent, size, tab, cnt, dva + i))
lines = []
for s, cid, parent, size, tab, cnt, rec in sorted(recs):
    lines.append(f'== {s} {cid:#010x} parent {H.get(parent, hex(parent))} size {size:#x} record {rec:#x} fields {cnt if cnt < 1000 else "?"}')
    if not (0 < cnt < 400) or not tab: continue
    t = rdl(tab, 0x28 * cnt)
    if not t: continue
    rows = []
    for j in range(cnt):
        fl, crc, tid, sub, w = struct.unpack_from('<IIIII', t, 0x28 * j)
        rows.append(((w >> 16) // 4, w & 0xffff, crc, tid, sub >> 16))
    for off, ty, crc, tid, sub in sorted(rows):
        lines.append(f'   +{off:#05x} type {ty:#04x}{"/" + hex(sub) if sub else "":7s} {H.get(crc, "?" + hex(crc)):40s} {H.get(tid, hex(tid)) if tid else ""}')
open(out, 'w', encoding='utf-8').write('\n'.join(lines) + '\n')
print(len(recs), 'classes ->', out)

r"""fhmem.py: read the running game's memory (read only) for checks and tests.

    import fhmem
    m = fhmem.Game()                 # attaches to scimitar_memtagfinal_x64.exe
    nodes = m.move_nodes([0xd3748d91])          # {id: [node addresses]} (every loaded copy)
    m.q(addr) / m.d(addr) / m.f(addr) / m.rd(addr, n)
    m.cls(obj) -> registry class header rva of an engine object (vtable slot 7 = lea rax,[header]; ret) or None
"""
import ctypes, struct, subprocess, re
from ctypes import wintypes as W

MOVE_NODE_VT = 0x33D4A20          # ActorFightDecisionClipNode vtable rva

class MBI(ctypes.Structure):
    _fields_ = [('BaseAddress', ctypes.c_void_p), ('AllocationBase', ctypes.c_void_p), ('AllocationProtect', W.DWORD),
                ('PartitionId', W.WORD), ('RegionSize', ctypes.c_size_t), ('State', W.DWORD), ('Protect', W.DWORD),
                ('Type', W.DWORD)]

def game_pid():
    out = subprocess.run(['tasklist', '/FI', 'IMAGENAME eq scimitar_memtagfinal_x64.exe', '/FO', 'CSV', '/NH'],
                         capture_output=True, text=True).stdout
    m = re.search(r'"scimitar_memtagfinal_x64\.exe","(\d+)"', out)
    return int(m.group(1)) if m else 0

class Game:
    def __init__(self, pid=None):
        self.pid = pid or game_pid()
        if not self.pid: raise RuntimeError('game not running')
        self.k = ctypes.WinDLL('kernel32', use_last_error=True)
        self.k.OpenProcess.restype = W.HANDLE
        self.k.VirtualQueryEx.argtypes = [W.HANDLE, ctypes.c_void_p, ctypes.POINTER(MBI), ctypes.c_size_t]
        self.h = self.k.OpenProcess(0x0410, False, self.pid)          # query + read only
        if not self.h: raise RuntimeError('OpenProcess failed')
        mods = (ctypes.c_void_p * 1024)(); need = W.DWORD()
        ctypes.WinDLL('psapi').EnumProcessModulesEx(self.h, mods, ctypes.sizeof(mods), ctypes.byref(need), 3)
        self.base = mods[0]

    def rd(self, a, n):
        if not a: return None
        b = ctypes.create_string_buffer(n); r = ctypes.c_size_t()
        ok = self.k.ReadProcessMemory(self.h, ctypes.c_void_p(a), b, n, ctypes.byref(r))
        return b.raw if ok and r.value == n else None
    def q(self, a):
        b = self.rd(a, 8); return struct.unpack('<Q', b)[0] if b else 0
    def d(self, a):
        b = self.rd(a, 4); return struct.unpack('<I', b)[0] if b else None
    def i(self, a):
        b = self.rd(a, 4); return struct.unpack('<i', b)[0] if b else None
    def f(self, a):
        b = self.rd(a, 4); return struct.unpack('<f', b)[0] if b else None

    def cls(self, obj):
        """registry class header rva of an engine object, or None"""
        vt = self.q(obj)
        if not (self.base <= vt < self.base + 0x6000000): return None
        fn = self.q(vt + 7 * 8)
        b = self.rd(fn, 8)
        if not b or b[:3] != b'\x48\x8d\x05' or b[7] != 0xC3: return None
        return fn + 7 + struct.unpack_from('<i', b, 3)[0] - self.base

    def regions(self, writable=True):
        a, m = 0x10000, MBI()
        while a < 0x7FFFFFFFFFFF and self.k.VirtualQueryEx(self.h, ctypes.c_void_p(a), ctypes.byref(m), ctypes.sizeof(m)):
            base, size = m.BaseAddress or 0, m.RegionSize
            if m.State == 0x1000 and not (m.Protect & 0x100) and m.Type != 0x1000000 and (not writable or m.Protect & 0x04):
                yield base, size
            a = base + size

    def scan_ptr(self, value, fn):
        """calls fn(address) for every 8-aligned qword == value in writable private memory"""
        pat = struct.pack('<Q', value)
        for base, size in self.regions():
            off = 0
            while off < size:
                n = min(size - off, 64 << 20); raw = self.rd(base + off, n)
                if raw:
                    i = raw.find(pat)
                    while i >= 0:
                        if i % 8 == 0: fn(base + off + i, raw, i)
                        i = raw.find(pat, i + 1)
                off += n

    def move_nodes(self, ids=None):
        """{move id: [node addresses]} for the given ids (None = every loaded move)"""
        want = set(ids) if ids else None
        res = {}
        def hit(a, raw, i):
            if i + 0x20 > len(raw): return
            nid = struct.unpack_from('<Q', raw, i + 0x18)[0]
            if want is None or nid in want: res.setdefault(nid, []).append(a)
        self.scan_ptr(self.base + MOVE_NODE_VT, hit)
        return res

    def array(self, a):
        """engine array at a: (pointer, count) with count = low 14 bits of the u32 at +8"""
        p = self.q(a); c = self.d(a + 8)
        return p, (c & 0x3FFF) if c is not None else 0

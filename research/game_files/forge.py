"""Reader for the game's .forge archives (prototype,
checked against this install). Archive header/tables are XXTEA blocks keyed by file offset; entry
payloads may have a 0x400-byte XXTEA prefix keyed by the fileID; data is Oodle-compressed (the game's
own oo2core_7_win64.dll)."""
import ctypes, os, struct, sys

sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
GAME = paths.GAME
DELTA = 0x9E3779B9
M32 = 0xFFFFFFFF

def _crc_table():
    t = []
    for i in range(256):
        c = i << 24
        for _ in range(8):
            c = ((c << 1) ^ 0x04C11DB7) if c & 0x80000000 else (c << 1)
        t.append(c & M32)
    return t

CRC = _crc_table()
CANDS = [[CRC[r * 8 + j] for j in idx] for idx in ([6, 5, 2, 1], [6, 4, 3, 2], [7, 6, 4, 2]) for r in range(32)]

def _okey(k, off):
    a = ((k[0] | k[1] << 32) - off) & 0xFFFFFFFFFFFFFFFF
    b = ((k[2] | k[3] << 32) + off) & 0xFFFFFFFFFFFFFFFF
    return [a & M32, a >> 32, b & M32, b >> 32]

def decrypt(data, key, off):
    k = _okey(key, off)
    n = len(data) // 4
    v = list(struct.unpack_from('<%dI' % n, data)) if n else []
    if n >= 2:
        rounds = 6 + 52 // n
        s = (rounds * DELTA) & M32
        y = v[0]
        for _ in range(rounds):
            e = (s >> 2) & 3
            for p in range(n - 1, -1, -1):
                z = v[(p + n - 1) % n]
                mx = ((((z >> 5) ^ (y << 2)) + ((y >> 3) ^ (z << 4))) ^ ((s ^ y) + (k[(p & 3) ^ e] ^ z))) & M32
                v[p] = (v[p] - mx) & M32
                y = v[p]
            s = (s - DELTA) & M32
    out = bytearray(struct.pack('<%dI' % n, *v)) if n else bytearray()
    ob = struct.pack('<Q', off & 0xFFFFFFFFFFFFFFFF)
    for i, b in enumerate(data[n * 4:]):
        out.append(b ^ ob[i])
    return bytes(out)

_oo = None
def oodle():
    global _oo
    if _oo is None:
        _oo = ctypes.WinDLL(os.path.join(GAME, 'oo2core_7_win64.dll'))
        _oo.OodleLZ_Decompress.restype = ctypes.c_int64
        _oo.OodleLZ_Decompress.argtypes = [ctypes.c_void_p, ctypes.c_int64, ctypes.c_void_p, ctypes.c_int64] + [ctypes.c_int] * 3 + [ctypes.c_void_p, ctypes.c_int64, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_int64, ctypes.c_int]
    return _oo

def decompress(src, size):
    out = ctypes.create_string_buffer(size)
    r = oodle().OodleLZ_Decompress(src, len(src), out, size, 1, 0, 0, None, 0, None, None, None, 0, 3)
    if r != size:
        raise ValueError('oodle %d != %d' % (r, size))
    return out.raw

TRAILER = 0xF3508EA0
ALT = 0xF30508EAAE80503F

class Forge:
    def __init__(self, path):
        self.path = path
        self.f = open(path, 'rb')
        head = self.f.read(8)
        self.key = next((k for k in CANDS if decrypt(head, k, 0) == b'scimitar'), None)
        if self.key is None: raise ValueError('no forge key: ' + path)
        h = self.block(9, 0x411)
        self.version, dho = struct.unpack_from('<II', h, 0)
        dh = self.block(dho, 0x2c)
        table = struct.unpack_from('<Q', dh, 0x24)[0]
        self.entries = []
        while table not in (0, 0xFFFFFFFFFFFFFFFF):
            t = self.block(table, 0x30)
            cnt = struct.unpack_from('<I', t, 0)[0]; arr = struct.unpack_from('<Q', t, 8)[0]
            self.f.seek(arr); raw = self.f.read(cnt * 20)
            for i in range(cnt):
                e = decrypt(raw[i * 20:i * 20 + 20], self.key, arr + i * 20)
                off, fid, size = struct.unpack('<QQI', e)
                self.entries.append((off, fid, size))
            table = struct.unpack_from('<Q', t, 0x10)[0]
    def block(self, off, n):
        self.f.seek(off); return decrypt(self.f.read(n), self.key, off)
    def raw(self, e):
        self.f.seek(e[0]); return self.f.read(e[2])
    def read(self, e):
        raw = bytearray(self.raw(e)); fid = e[1]
        def trailer(b):
            if len(b) < 8: return None
            sz, tag = struct.unpack_from('<II', b, len(b) - 8)
            return sz if (tag & 0xFFFFFFF0) == TRAILER and (tag & 0xF) in (9, 11) else None
        sz = trailer(raw)
        if sz is not None: return decompress(bytes(raw[:-8]), sz)
        flag = raw.pop()
        if flag:
            n = len(raw); L = min(n, 0x400)
            k = [fid & M32, fid >> 32, fid & M32, fid >> 32]
            raw[:L] = decrypt(bytes(raw[:L]), k, n)
        sz = trailer(raw)
        if sz is not None: return decompress(bytes(raw[:-8]), sz)
        if len(raw) >= 13 and struct.unpack_from('<Q', raw, 0)[0] == ALT:
            return decompress(bytes(raw[13:]), struct.unpack_from('<I', raw, 8)[0])
        return bytes(raw)

if __name__ == '__main__':
    p = sys.argv[1] if len(sys.argv) > 1 else os.path.join(GAME, 'gameobjectpc_00.forge')
    fg = Forge(p)
    print(os.path.basename(p), 'version', fg.version, 'entries', len(fg.entries), 'key', [hex(x) for x in fg.key])
    ok = 0
    for e in fg.entries[:5]:
        try:
            d = fg.read(e); ok += 1
            print(' fid %016x size %d -> %d bytes, head %s' % (e[1], e[2], len(d), d[:24].hex()))
        except Exception as ex:
            print(' fid %016x size %d -> ERROR %s' % (e[1], e[2], ex))

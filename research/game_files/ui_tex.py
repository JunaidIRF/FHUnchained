"""Inline UI textures (TextureMap objects, class 0xA2B7E917, embedded in gameobjectpc containers).
Layout after the name end t: t+2 u64 objectId again, t+10 u32 class, t+18 u32 engine format,
t+53/57 width/height, t+65 mips, t+94 chain size, t+98 pixel data (BCn, largest mip first)."""
import sys, os, struct, io
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import forge
TM = 0xA2B7E917
FMT = {2: (71, 8), 3: (71, 8), 4: (74, 16), 5: (77, 16), 6: (83, 16), 14: (80, 8), 16: (98, 16), 0: (28, 0)}

def level_bytes(fmt, w, h):
    dx, bb = FMT[fmt]
    if bb == 0: return w * h * 4
    return max(1, (w + 3) // 4) * max(1, (h + 3) // 4) * bb

def inline_maps(d):
    pat = struct.pack('<I', TM); i = d.find(pat)
    while i >= 0:
        s = i - 9
        if s >= 0 and d[s + 8] in (0x26, 0x27):
            ln = d[i + 4]; nm = d[i + 5:i + 5 + ln]
            t = i + 5 + ln
            if all(32 <= c < 127 for c in nm) and t + 98 <= len(d):
                oid = struct.unpack_from('<Q', d, s)[0]
                if struct.unpack_from('<Q', d, t + 2)[0] == oid and struct.unpack_from('<I', d, t + 10)[0] == TM:
                    u = lambda o: struct.unpack_from('<I', d, t + o)[0]
                    fmt, w, h, mips, size = u(18), u(53), u(57), u(65), u(94)
                    if fmt in FMT and 0 < w <= 8192 and 0 < h <= 8192 and 0 < mips <= 16:
                        top = level_bytes(fmt, w, h)
                        if size >= top and t + 98 + size <= len(d):
                            yield nm.decode(), oid, fmt, w, h, d[t + 98:t + 98 + top]
        i = d.find(pat, i + 1)

def to_image(fmt, w, h, data):
    from PIL import Image
    dx, bb = FMT[fmt]
    if bb == 0: return Image.frombytes('RGBA', (w, h), data)
    hdr = struct.pack('<4sIIIIIII44sIIIIIIIIIIIII', b'DDS ', 124, 0x1007 | 0x80000, h, w, len(data), 0, 1, b'\0' * 44,
                      32, 4, 0x30315844, 0, 0, 0, 0, 0, 0x1000, 0, 0, 0, 0)
    dx10 = struct.pack('<IIIII', dx, 3, 0, 1, 0)
    return Image.open(io.BytesIO(hdr + dx10 + data)).convert('RGBA')

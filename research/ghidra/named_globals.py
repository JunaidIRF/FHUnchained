# python named_globals.py <exe> <out.tsv>
# Globals whose static initializer stores a string pointer: "lea r64,[rip+S]" then (within a few instructions)
# "mov [rip+D],r64" with S a C string in the exe. Flow messages are such objects (name pointer at +8: object = D-8),
# e.g. PlayMenuSingleplayer at rva 0x46C9790. Output: rva of D, rva of D-8, string.
import re, struct, sys
exe, out = sys.argv[1], sys.argv[2]
d = open(exe, 'rb').read()
pe = struct.unpack_from('<I', d, 0x3C)[0]
n = struct.unpack_from('<H', d, pe + 6)[0]
o0 = pe + 24 + struct.unpack_from('<H', d, pe + 20)[0]
secs = []
for i in range(n):
    o = o0 + 40 * i
    vsz, va, rsz, raw = struct.unpack_from('<IIII', d, o + 8)
    secs.append((d[o:o + 8].rstrip(b'\0'), va, vsz, raw, rsz, struct.unpack_from('<I', d, o + 36)[0]))
def off(r):
    for nm, va, vsz, raw, rsz, ch in secs:
        if va <= r < va + min(vsz, rsz): return raw + r - va
    return None
def cstr(r):
    p = off(r)
    if p is None: return None
    e = d.find(b'\0', p, p + 200)
    if e <= p: return None
    s = d[p:e]
    return s.decode('latin1') if all(32 <= c < 127 for c in s) else None
data_va = [(va, va + vsz) for nm, va, vsz, raw, rsz, ch in secs if nm == b'.data']
text = [s for s in secs if s[0] == b'.text'][0]
nm, tva, tvsz, traw, trsz, ch = text
blob = d[traw:traw + min(tvsz, trsz)]
cls = lambda xs: b'[' + b''.join(re.escape(bytes([x])) for x in xs) + b']'
lea = re.compile(cls([0x48, 0x4c]) + re.escape(bytes([0x8d])) + cls([5, 13, 21, 29, 37, 45, 53, 61]), re.S)
res = {}
for m in lea.finditer(blob):
    i = m.start()
    rex, modrm = blob[i], blob[i + 2]
    reg = ((modrm >> 3) & 7) | (8 if rex & 4 else 0)
    s_rva = tva + i + 7 + struct.unpack_from('<i', blob, i + 3)[0]
    s = cstr(s_rva)
    if not s or len(s) < 3: continue
    # look ahead up to 24 bytes for mov [rip+disp], reg  (REX.W 89 /r, mod=00 rm=101)
    j = i + 7
    while j < i + 31 and j + 7 <= len(blob):
        r2, op, mr = blob[j], blob[j + 1], blob[j + 2]
        if r2 in (0x48, 0x4c) and op == 0x89 and (mr & 0xC7) == 0x05:
            reg2 = ((mr >> 3) & 7) | (8 if r2 & 4 else 0)
            if reg2 == reg:
                dst = tva + j + 7 + struct.unpack_from('<i', blob, j + 3)[0]
                if any(a <= dst < b for a, b in data_va): res[dst] = s
                break
        j += 1
with open(out, 'w', encoding='utf-8') as f:
    f.write('# field rva\tobject rva (field - 8)\tstring\n')
    for k in sorted(res): f.write('%x\t%x\t%s\n' % (k, k - 8, res[k]))
print(len(res), 'named globals ->', out)
for k in (0x46C9798, 0x46CBA18, 0x46C9438, 0x46C9A48): print('check %x' % (k - 8), res.get(k))

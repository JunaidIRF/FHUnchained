# python vtables.py <exe> <registry dump> <out.tsv>
# Finds every vtable in the exe's read-only data (runs of pointers into the code section) and names the ones
# that belong to registry classes: the engine's classes have no RTTI, but vtable slot 7 is
# "lea rax,[rip+X]; ret" where X = the class header = registry record - 0x40 (registry_70737.txt, live_memory/regdump.py).
# Output columns: vtable rva, class name (or ""), parent, slot count, then the method rvas (space separated).
import struct, sys, re, bisect

exe, regf, outf = sys.argv[1], sys.argv[2], sys.argv[3]
data = open(exe, 'rb').read()
pe = struct.unpack_from('<I', data, 0x3C)[0]
nsec = struct.unpack_from('<H', data, pe + 6)[0]
optsz = struct.unpack_from('<H', data, pe + 20)[0]
base = struct.unpack_from('<Q', data, pe + 24 + 24)[0]
secs = []
for i in range(nsec):
    o = pe + 24 + optsz + 40 * i
    name = data[o:o + 8].rstrip(b'\0').decode('latin1')
    vsz, va, rsz, raw = struct.unpack_from('<IIII', data, o + 8)
    ch = struct.unpack_from('<I', data, o + 36)[0]
    secs.append((name, va, vsz, raw, rsz, ch))
code = [(va, va + vsz) for (n, va, vsz, raw, rsz, ch) in secs if ch & 0x20000000]
def is_code(rva): return any(a <= rva < b for a, b in code)
def rva2off(rva):
    for (n, va, vsz, raw, rsz, ch) in secs:
        if va <= rva < va + rsz: return raw + rva - va
    return None

# exception directory (.pdata): function starts, to require that vtable slots point at function starts
dd = pe + 24 + 112
pdata_rva, pdata_sz = struct.unpack_from('<II', data, dd + 8 * 3)
starts = set()
po = rva2off(pdata_rva)
for i in range(pdata_sz // 12):
    b, e, u = struct.unpack_from('<III', data, po + 12 * i)
    starts.add(b)
print('functions in .pdata:', len(starts))

# registry: record va -> (name, parent)
reg = {}
for ln in open(regf, encoding='utf-8', errors='replace'):
    m = re.match(r'^== (\S+) 0x[0-9a-f]+ parent (\S+) size \S+ record 0x([0-9a-f]+)', ln)
    if m: reg[int(m.group(3), 16)] = (m.group(1), m.group(2))
print('registry records:', len(reg))

def slot_class(fn_rva):
    o = rva2off(fn_rva)
    if o is None: return None
    b = data[o:o + 8]
    if b[:3] == b'\x48\x8d\x05' and b[7:8] == b'\xc3':
        hdr = base + fn_rva + 7 + struct.unpack_from('<i', b, 3)[0]
        return reg.get(hdr + 0x40)
    return None

# addresses the code loads with "lea r64,[rip+X]" (constructors installing a vtable): where vtables start
import re as _re
lea_t = set()
for (n, va, vsz, raw, rsz, ch) in secs:
    if not (ch & 0x20000000): continue
    blob = data[raw:raw + min(vsz, rsz)]
    cls_ = lambda xs: b'[' + b''.join(_re.escape(bytes([x])) for x in xs) + b']'
    pat = _re.compile(cls_([0x48, 0x4c]) + _re.escape(bytes([0x8d])) + cls_([5, 13, 21, 29, 37, 45, 53, 61]), _re.DOTALL)
    for m in pat.finditer(blob):
        i = m.start()
        if i + 7 > len(blob): continue
        lea_t.add(va + i + 7 + struct.unpack_from('<i', blob, i + 3)[0])
print('lea targets:', len(lea_t))

rows = []
for (n, va, vsz, raw, rsz, ch) in secs:
    if ch & 0x20000000 or not (ch & 0x40000000) or (ch & 0x80000000): continue   # read-only initialised data
    off = 0; end = min(vsz, rsz) - 8
    while off <= end:
        p = struct.unpack_from('<Q', data, raw + off)[0]
        r = p - base
        if 0 <= r < 0x80000000 and is_code(r) and r in starts:
            # previous qword must not be a code pointer (start of the run)
            j = off; meth = []
            while j <= end:
                q = struct.unpack_from('<Q', data, raw + j)[0] - base
                if 0 <= q < 0x80000000 and is_code(q): meth.append(q); j += 8      # leaf stubs are not in .pdata
                else: break
            # split the run where the code references an address (each vtable start is referenced)
            cuts = [k for k in range(len(meth)) if k == 0 or (va + off + 8 * k) in lea_t]
            for ci, k0 in enumerate(cuts):
                k1 = cuts[ci + 1] if ci + 1 < len(cuts) else len(meth)
                mm = meth[k0:k1]
                if len(mm) < 3: continue
                cls = slot_class(mm[7]) if len(mm) > 7 else None
                rows.append((va + off + 8 * k0, cls[0] if cls else '', cls[1] if cls else '', mm))
            off = j
        else:
            off += 8
named = sum(1 for r in rows if r[1])
with open(outf, 'w', encoding='utf-8') as f:
    f.write('# vtable_rva\tclass\tparent\tslots\tmethods (rva)\n')
    for (v, c, p, m) in rows:
        f.write('%x\t%s\t%s\t%d\t%s\n' % (v, c, p, len(m), ' '.join('%x' % x for x in m)))
print('vtables:', len(rows), 'named:', named)

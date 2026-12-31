r"""disasm.py <rva> [count]: disassemble the game exe at an rva with capstone, for
functions Ghidra did not define (q.py fn says "not in the dump"). Stops after `count` instructions (default 80)
or at the first ret/int3 run. Call targets are shown as rvas with the function name from functions.tsv.
"""
import os, sys, struct, capstone

sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
EXE = paths.EXE
FUNCS = os.path.join(paths.OUT, 'functions.tsv')
IMG = 0x140000000

def sections(raw):
    pe = struct.unpack_from('<I', raw, 0x3C)[0]
    n = struct.unpack_from('<H', raw, pe + 6)[0]; opt = struct.unpack_from('<H', raw, pe + 20)[0]
    s = pe + 24 + opt
    for i in range(n):
        vsz, va, rsz, ro = struct.unpack_from('<IIII', raw, s + 40 * i + 8)
        yield va, max(vsz, rsz), ro

def names():
    d = {}
    if os.path.exists(FUNCS):
        for ln in open(FUNCS, encoding='utf-8'):
            f = ln.split('\t')
            try: d[int(f[0], 16)] = f[2] if len(f) > 2 else ''
            except ValueError: pass
    return d

def main():
    rva = int(sys.argv[1], 16); cnt = int(sys.argv[2]) if len(sys.argv) > 2 else 80
    raw = open(EXE, 'rb').read()
    off = None
    for va, sz, ro in sections(raw):
        if va <= rva < va + sz: off = ro + rva - va
    if off is None: sys.exit('rva not in a section')
    nm = names()
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
    n = 0
    for ins in md.disasm(raw[off:off + cnt * 16], IMG + rva):
        txt = ins.op_str
        if ins.mnemonic in ('call', 'jmp') and txt.startswith('0x'):
            t = int(txt, 16) - IMG; txt = '%x %s' % (t, nm.get(t, ''))
        print('%x  %-8s %s' % (ins.address - IMG, ins.mnemonic, txt))
        n += 1
        if n >= cnt or ins.mnemonic in ('ret', 'int3'): break

if __name__ == '__main__':
    main()

"""Small static helper for the FH exe: xrefs (rip-relative + call/jmp rel32), disassembly, strings."""
import re, struct, sys
import pefile, capstone

import os, sys
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
EXE = paths.EXE
pe = pefile.PE(EXE, fast_load=True)
BASE = pe.OPTIONAL_HEADER.ImageBase
data = open(EXE, 'rb').read()
secs = [(BASE + s.VirtualAddress, s.Misc_VirtualSize, s.PointerToRawData, s.SizeOfRawData, s.Name.rstrip(b'\0').decode())
        for s in pe.sections]
TV, TS, TP, TR, _ = [s for s in secs if s[4] == '.text'][0]
tbytes = data[TP:TP + TR]
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)


def off2va(off):
    for va, vs, po, ps, n in secs:
        if po <= off < po + ps:
            return va + off - po


def va2off(va):
    for v, vs, po, ps, n in secs:
        if v <= va < v + ps:
            return po + va - v


def read(va, n):
    o = va2off(va)
    return data[o:o + n]


def xrefs(target):
    out = []
    for m in re.finditer(rb'[\x05\x0d\x15\x1d\x25\x2d\x35\x3d]', tbytes):
        i = m.start()
        if TV + i + 5 + struct.unpack_from('<i', tbytes, i + 1)[0] == target:
            out.append(TV + i)
    for m in re.finditer(rb'[\xe8\xe9]', tbytes):
        i = m.start()
        if i + 5 <= len(tbytes) and TV + i + 5 + struct.unpack_from('<i', tbytes, i + 1)[0] == target:
            out.append(TV + i)
    return out


def dis(va, n=200):
    return '\n'.join('%x: %-8s %s' % (i.address, i.mnemonic, i.op_str) for i in md.disasm(read(va, n), va))


def func_start(va, back=0x4000):
    o = va2off(va)
    for k in range(o, o - back, -1):
        if data[k - 1] == 0xCC and data[k] != 0xCC:
            return off2va(k)


def cstr(va, n=200):
    b = read(va, n)
    return b.split(b'\0')[0].decode('latin1') if b else ''

# python movescan.py <pid> [out.txt] : every loaded move node (ActorFightDecisionClipNode) with its
# ability (on-hit effect), properties (damage etc.), stamina data and modifier/tag counts.
# Layout from the game's serializers (2026-12-07, see NOTES / memory project_moveset-editing).
import ctypes, sys, struct
from ctypes import wintypes as W
pid=int(sys.argv[1]); out=open(sys.argv[2],'w') if len(sys.argv)>2 else sys.stdout
k=ctypes.WinDLL('kernel32'); k.OpenProcess.restype=W.HANDLE
h=k.OpenProcess(0x0410,False,pid)
mods=(ctypes.c_void_p*1024)(); need=W.DWORD()
ctypes.WinDLL('psapi').EnumProcessModulesEx(h,mods,ctypes.sizeof(mods),ctypes.byref(need),3)
BASE=mods[0]
VT_NODE=BASE+0x33d4a20; VT_ABIL=BASE+0x3409550; VT_PROPS=BASE+0x3409488; VT_STAM=BASE+0x33d4958
class MBI(ctypes.Structure):
    _fields_=[('BaseAddress',ctypes.c_void_p),('AllocationBase',ctypes.c_void_p),('AllocationProtect',W.DWORD),('PartitionId',W.WORD),('RegionSize',ctypes.c_size_t),('State',W.DWORD),('Protect',W.DWORD),('Type',W.DWORD)]
k.VirtualQueryEx.argtypes=[W.HANDLE,ctypes.c_void_p,ctypes.POINTER(MBI),ctypes.c_size_t]
def rd(a,n):
    b=ctypes.create_string_buffer(n); r=ctypes.c_size_t()
    if not a or not k.ReadProcessMemory(h,ctypes.c_void_p(a),b,n,ctypes.byref(r)) or r.value<n: return None
    return b.raw
def q(a):
    b=rd(a,8); return struct.unpack('<Q',b)[0] if b else 0
pat=struct.pack('<Q',VT_NODE)
a=0x10000; m=MBI(); nodes=[]
while a<0x7fffffffffff and k.VirtualQueryEx(h,ctypes.c_void_p(a),ctypes.byref(m),ctypes.sizeof(m)):
    base=m.BaseAddress or 0; size=m.RegionSize
    if m.State==0x1000 and (m.Protect&0x04) and not (m.Protect&0x100) and m.Type!=0x1000000:
        off=0
        while off<size:
            n=min(size-off,64<<20); raw=rd(base+off,n)
            if raw:
                i=raw.find(pat)
                while i>=0:
                    if (base+off+i)%8==0: nodes.append(base+off+i)
                    i=raw.find(pat,i+1)
            off+=n
    a=base+size
def find_vt(start, size, vt, depth=2):
    """pointers inside [start,start+size) that point at an object with vtable vt (follow up to depth)"""
    raw=rd(start,size); res=[]
    if not raw: return res
    for o in range(0,size-7,8):
        p=struct.unpack_from('<Q',raw,o)[0]
        if p<0x10000 or p>0x7fffffffffff: continue
        if q(p)==vt: res.append((o,p))
        elif depth>1:
            for o2,p2 in find_vt(p,0x40,vt,depth-1): res.append((o,p2))
    return res
f=lambda b,o: struct.unpack_from('<f',b,o)[0]
I=lambda b,o: struct.unpack_from('<i',b,o)[0]
print(f'base {BASE:#x}, {len(nodes)} move nodes', file=out)
for nd in nodes:
    b=rd(nd,0x4c8)
    if not b: continue
    line=f'node {nd:#x} n10 {struct.unpack_from("<I",b,0x10)[0]:#x} n18 {struct.unpack_from("<I",b,0x18)[0]:#x} range {f(b,0x430):.2f} f39c {f(b,0x39c):.1f} 3d8 {I(b,0x3d8)} 3dc {I(b,0x3dc)} bytes4b8 {b[0x4b8:0x4c4].hex()}'
    ah=struct.unpack_from('<Q',b,0x410)[0]; ab=q(ah) if ah else 0   # handle -> object
    if ab and q(ab)==VT_ABIL:
        line+=f' abil_id {q(ah+0x10):#x}'
        a2=rd(ab,0xc0)
        line+=f' | ability 20:{I(a2,0x20)} 24:{I(a2,0x24)} 28:{I(a2,0x28)} 2c:{I(a2,0x2c)} revenge {f(a2,0x58):.1f} flags b0-bf {a2[0xb0:0xc0].hex()} mods {struct.unpack_from("<I",a2,0x68)[0]&0x3fff}'
        for o,p in find_vt(ab+0x30,0x30,VT_PROPS):
            pb=rd(p,0x28)
            line+=f' | props@{o:#x} 8:{I(pb,8)}/{f(pb,8):.2f} c:{I(pb,0xc)}/{f(pb,0xc):.2f} 10:{I(pb,0x10)}/{f(pb,0x10):.2f} 14:{f(pb,0x14):.2f} 18:{f(pb,0x18):.2f} 1c:{I(pb,0x1c)}/{f(pb,0x1c):.2f} bytes {pb[0x20:0x24].hex()}'
    for o,p in find_vt(nd+0x3a8,0x28,VT_STAM):
        sb=rd(p,0x20)
        line+=f' | stamina@{o:#x} 8:{I(sb,8)}/{f(sb,8):.2f} 18:{sb[0x18]}'
    line+=f' | tags {struct.unpack_from("<I",b,0x420)[0]&0x3fff} modifiers {struct.unpack_from("<I",b,0x4a8)[0]&0x3fff} defphases {struct.unpack_from("<I",b,0x3e8)[0]&0x3fff}'
    print(line, file=out)

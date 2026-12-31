# python moveread.py <pid> <ability|move> <id hex> : values of every loaded copy (external read, for checking fh_move)
import ctypes, sys, struct
from ctypes import wintypes as W
pid=int(sys.argv[1]); kind=sys.argv[2]; want=int(sys.argv[3],16)
k=ctypes.WinDLL('kernel32'); k.OpenProcess.restype=W.HANDLE
h=k.OpenProcess(0x0410,False,pid)
mods=(ctypes.c_void_p*1024)(); need=W.DWORD()
ctypes.WinDLL('psapi').EnumProcessModulesEx(h,mods,ctypes.sizeof(mods),ctypes.byref(need),3); B=mods[0]
VT_NODE=B+0x33d4a20; VT_ABIL=B+0x3409550; VT_PROPS=B+0x3409488; VT_STAM=B+0x33d4958; VT_PH=B+0x33d4870
class MBI(ctypes.Structure):
    _fields_=[('BaseAddress',ctypes.c_void_p),('AllocationBase',ctypes.c_void_p),('AllocationProtect',W.DWORD),('PartitionId',W.WORD),('RegionSize',ctypes.c_size_t),('State',W.DWORD),('Protect',W.DWORD),('Type',W.DWORD)]
k.VirtualQueryEx.argtypes=[W.HANDLE,ctypes.c_void_p,ctypes.POINTER(MBI),ctypes.c_size_t]
def rd(a,n):
    b=ctypes.create_string_buffer(n); r=ctypes.c_size_t()
    if not a or not k.ReadProcessMemory(h,ctypes.c_void_p(a),b,n,ctypes.byref(r)) or r.value<n: return None
    return b.raw
q=lambda a: struct.unpack('<Q',rd(a,8))[0] if rd(a,8) else 0
pat=struct.pack('<Q',VT_NODE); a=0x10000; m=MBI(); nodes=[]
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
seen=set(); n=0
for nd in nodes:
    nid=q(nd+0x18); hd=q(nd+0x410); ab=q(hd) if hd else 0
    aid=q(ab+0x18) if ab and q(ab)==VT_ABIL else 0
    if (kind=='move' and nid!=want) or (kind=='ability' and aid!=want): continue
    n+=1
    line=f'node {nd:#x} move {nid:x} ability {aid:x}'
    if aid:
        p=q(ab+0x38); pb=rd(p,0x28) if p and q(p)==VT_PROPS else None
        a2=rd(ab,0xc0)
        if pb and ab not in seen:
            seen.add(ab)
            line+=' | damage %.2f stamina_damage %.2f bleed %.2f unblockable %d interruptible %d | kill %d bleed %d stun %d unbal %d chip %d revenge %d'%(
                struct.unpack_from('<f',pb,8)[0],struct.unpack_from('<f',pb,0xc)[0],struct.unpack_from('<f',pb,0x10)[0],pb[0x20],pb[0x21],
                a2[0xb6],a2[0xb7],a2[0xb8],a2[0xb4],a2[0xb2],a2[0xb9])
    st=q(nd+0x3b0)
    if st and q(st)==VT_STAM: line+=' | stamina_cost %d'%struct.unpack('<i',rd(st+8,4))[0]
    line+=' | range %.2f'%struct.unpack('<f',rd(nd+0x430,4))[0]
    arr=q(nd+0x3e0); cnt=struct.unpack('<I',rd(nd+0x3e8,4))[0]&0x3fff
    ph=[]
    for j in range(min(cnt,16)):
        p=q(arr+8*j)
        if p and q(p)==VT_PH: ph.append(rd(p+0x20,6).hex())
    line+=' | phases(+20..25) '+','.join(ph)
    print(line)
print(n,'copies')

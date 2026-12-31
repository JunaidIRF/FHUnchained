# python phasedump.py <pid> <out.json> : every loaded move's range and defense phase flags (+0x20..+0x25), for checking file extraction
import ctypes, sys, struct, json
from ctypes import wintypes as W
pid=int(sys.argv[1])
k=ctypes.WinDLL('kernel32'); k.OpenProcess.restype=W.HANDLE
h=k.OpenProcess(0x0410,False,pid)
mods=(ctypes.c_void_p*1024)(); need=W.DWORD()
ctypes.WinDLL('psapi').EnumProcessModulesEx(h,mods,ctypes.sizeof(mods),ctypes.byref(need),3); B=mods[0]
VT_NODE=B+0x33d4a20; VT_PH=B+0x33d4870
class MBI(ctypes.Structure):
    _fields_=[('BaseAddress',ctypes.c_void_p),('AllocationBase',ctypes.c_void_p),('AllocationProtect',W.DWORD),('PartitionId',W.WORD),('RegionSize',ctypes.c_size_t),('State',W.DWORD),('Protect',W.DWORD),('Type',W.DWORD)]
k.VirtualQueryEx.argtypes=[W.HANDLE,ctypes.c_void_p,ctypes.POINTER(MBI),ctypes.c_size_t]
def rd(a,n):
    b=ctypes.create_string_buffer(n); r=ctypes.c_size_t()
    if not a or not k.ReadProcessMemory(h,ctypes.c_void_p(a),b,n,ctypes.byref(r)) or r.value<n: return None
    return b.raw
q=lambda a: struct.unpack('<Q',rd(a,8))[0] if rd(a,8) else 0
pat=struct.pack('<Q',VT_NODE); a=0x10000; m=MBI(); out={}
while a<0x7fffffffffff and k.VirtualQueryEx(h,ctypes.c_void_p(a),ctypes.byref(m),ctypes.sizeof(m)):
    base=m.BaseAddress or 0; size=m.RegionSize
    if m.State==0x1000 and (m.Protect&0x04) and not (m.Protect&0x100) and m.Type!=0x1000000:
        off=0
        while off<size:
            n=min(size-off,64<<20); raw=rd(base+off,n)
            if raw:
                i=raw.find(pat)
                while i>=0:
                    nd=base+off+i
                    if nd%8==0:
                        b=rd(nd,0x4c8)
                        if b:
                            nid=struct.unpack_from('<Q',b,0x18)[0]; arr=struct.unpack_from('<Q',b,0x3e0)[0]; cnt=struct.unpack_from('<I',b,0x3e8)[0]&0x3fff
                            ph=[]
                            for j in range(min(cnt,32)):
                                p=q(arr+8*j)
                                if p and q(p)==VT_PH: ph.append(rd(p+0x20,6).hex())
                            out['%x'%nid]={'range':round(struct.unpack_from('<f',b,0x430)[0],4),'phases':ph}
                    i=raw.find(pat,i+1)
            off+=n
    a=base+size
json.dump(out,open(sys.argv[2],'w'))
print(len(out),'moves')

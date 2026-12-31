# python cls.py <ClassName> ... : class record from the game's type registry: parent, size, fields (name hash -> name)
import pefile, os, struct, sys, zlib, re
sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools')); import paths
import crcnames
EXE=paths.EXE
pe=pefile.PE(EXE, fast_load=True); base=pe.OPTIONAL_HEADER.ImageBase
H=crcnames.names()
img=open(EXE,'rb').read()
data=[s for s in pe.sections if s.Name.startswith(b'.data')][0]
dd=data.get_data(); dva=base+data.VirtualAddress
def rd(va,n): return pe.get_data(va-base,n)
for name in sys.argv[1:]:
    cid=zlib.crc32(name.encode())
    m=re.search(re.escape(name.encode())+b'\x00', img)
    # all string occurrences
    svas=[]
    for mm in re.finditer(b'\x00'+re.escape(name.encode())+b'\x00', img):
        try: svas.append(pe.get_rva_from_offset(mm.start()+1)+base)
        except Exception: pass
    rec=None
    for sva in svas:
        pat=struct.pack('<Q',sva)
        i=dd.find(pat)
        while i>=0:
            nxt=struct.unpack_from('<Q',dd,i+8)[0]
            if nxt&0xffffffff==cid or nxt>>32==cid: rec=dva+i; break
            i=dd.find(pat,i+1)
        if rec: break
    if not rec: print(name,'record not found'); continue
    nxt=struct.unpack('<Q',rd(rec+8,8))[0]
    lo,hi=nxt&0xffffffff,nxt>>32
    parent=lo if hi==cid else hi
    size=struct.unpack('<I',rd(rec+0x10,4))[0]
    props,cnt=struct.unpack('<QQ',rd(rec-0x40,16))
    print(f'== {name} id {cid:#x} parent {H.get(parent,hex(parent))} size {size:#x} record {rec:#x} fields {cnt}')
    if 0<cnt<400 and dva<=props<dva+len(dd):
        raw=rd(props,0x28*cnt)
        for i in range(cnt):
            r=raw[0x28*i:0x28*i+0x28]
            fl,h=struct.unpack_from('<II',r,0); ty=struct.unpack_from('<Q',r,8)[0]
            tid=ty&0xffffffff; tk=(ty>>32)&0xffff
            print(f'  {i:2d} {h:#010x} {H.get(h,"?"):34s} type {tk:#x} {H.get(tid,"") if tid else ""}')

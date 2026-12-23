"""Front end screens and their elements in the last capture. usage: uipage.py <screen name>"""
import sys
sys.path.insert(0,'tools')
from gmem import u,st,rd
import struct
m=u(0x33d448); n=u(m+8); a=u(m+0x28)
want=sys.argv[1].lower() if len(sys.argv)>1 else None
fl=lambda x:struct.unpack('<f',rd(x,4))[0]
def el(p,ind=0):
    print(' '*ind+'%X vt %X %-32s x %.1f y %.1f'%(p,u(p),st(u(p+0x60)),fl(p+0x40) if 0 else 0,0))
for i in range(n):
    nm=st(u(a+i*12)); p=u(a+i*12+4)
    if not p: continue
    o=u(p); s=u(o+4) if o else 0
    if want is None: print(i,nm,hex(s)); continue
    if nm.lower()==want:
        print(nm,hex(s),'vt',hex(u(s)))
        for j in range(u(s+0x10)): el(u(u(s+0x18)+j*4))

"""The game's string table in the last capture. usage: strtab.py <regex on key or text>"""
import re,sys,struct
sys.path.insert(0,'tools')
from gmem import u,st,rd
def find(mgr,name):
    n=u(mgr+8); a=u(mgr+0x28)
    for i in range(n):
        if st(u(a+i*12)).lower()==name.lower(): return u(u(a+i*12+4))
m=u(0x33d454)
T=None
name=st(0x2cc604)
T=find(m,name)
if __name__=='__main__':
    print('table',name,hex(T or 0),[hex(u(T+i*4)) for i in range(10)])
    h=u(T+0x18); b=u(h); n=u(h+4)
    for i in range(n):
        p=u(b+i*4)
        while p:
            idx=u(p); k=st(u(p+8)); e=u(T+0x1c)+idx*24; t=st(u(e+4),100)
            if re.search(sys.argv[1],k+'='+t): print(idx,k,hex(u(e+4)),repr(t),[hex(u(e+j*4)) for j in range(6)])
            p=u(p+12)

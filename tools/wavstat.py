"""Level of a .wav every few seconds. usage: wavstat.py <file> [seconds per row] [seconds to add to the times]"""
import struct,sys,array,math
b=open(sys.argv[1],'rb').read(); step=float(sys.argv[2]) if len(sys.argv)>2 else 3; t0=float(sys.argv[3]) if len(sys.argv)>3 else 0
i=b.find(b'fmt '); tag,ch,rate,_,_,bits=struct.unpack_from('<HHIIHH',b,i+8); j=b.find(b'data')
n=min(struct.unpack_from('<I',b,j+4)[0],len(b)-j-8); w=bits//8; n-=n%(w*ch)
a=array.array({16:'h',32:'f'}[bits]); a.frombytes(b[j+8:j+8+n]); full=32768 if bits==16 else 1
print('format',tag,ch,'ch',rate,'Hz',bits,'bit; %.1f s; peak %.3f'%(len(a)/ch/rate,max(max(a),-min(a))/full))
k=int(step*rate)*ch
for s in range(0,len(a),k):
    x=a[s:s+k]; r=[math.sqrt(sum(v*v for v in x[c::ch])/max(1,len(x[c::ch])))/full for c in range(ch)]
    m=x[0::ch]; z=sum((m[q]<0)!=(m[q-1]<0) for q in range(1,len(m)))/max(1e-9,len(m)/rate)
    clip=sum(abs(v)>=full*.999 for v in x); jump=sum(abs(m[q]-m[q-1])>full*.5 for q in range(1,len(m)))
    print('%6.1f rms %s  zero cross/s %5d  clipped %d  jumps %d'%(t0+s/ch/rate,' '.join('%.3f'%v for v in r),z,clip,jump))

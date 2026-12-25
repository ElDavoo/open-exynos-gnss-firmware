import struct
b=open('out/snap.bin','rb').read(); n=struct.unpack_from('<I',b)[0]; O={}
for i in range(1,min(n,len(b)//16-1)+1):
    pc,a,v,t=struct.unpack_from('<4I',b,16*i)
    if pc==0: O[a]=v
M={}
for l in open('out/mine.txt'):
    if l.startswith('SNAP'):
        w=[int(x,16) for x in l.split()[1:]]
        for k in range(4): M[w[0]+4*k]=w[1+k]
print(n,len(O),len(M))
for a in sorted(O):
    if a in M and O[a]!=M[a] and not 0x80043000<=a<0x80043200: print(hex(a),'original',hex(O[a]),'mine',hex(M[a]))

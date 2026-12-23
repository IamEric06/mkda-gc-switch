#!/usr/bin/env python3
"""Lists the function names and addresses found in the .elf file on the user's own disc.

usage: makemap.py INPUT.elf OUTPUT.map
"""
import struct,sys
e=open(sys.argv[1],'rb').read(); h=struct.unpack_from('>HHIIIIIHHHHHH',e,16)
sh=[struct.unpack_from('>10I',e,h[5]+i*h[10]) for i in range(h[11])]
F=[]
for x in sh:
    if x[1]!=2: continue
    st=sh[x[6]]
    for i in range(x[5]//16):
        n,a,z,inf,_,ix=struct.unpack_from('>IIIBBH',e,x[4]+i*16)
        if inf&15==2 and z:
            o=st[4]+n; F.append((a,z,e[o:e.index(b'\0',o)].decode('latin1')))
F.sort()
bad=sum(F[i][0]+F[i][1]>F[i+1][0] for i in range(len(F)-1))
with open(sys.argv[2],'w') as f:
    f.write('.text section layout\n')
    for a,z,n in F: f.write(f'{a:08x} {z:08x} {a:08x} 0 {n}\n')
print(len(F),'functions; overlaps',bad)

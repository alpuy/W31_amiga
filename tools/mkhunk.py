#!/usr/bin/env python3
"""mkhunk ELF OUT [RESOURCES [DESCRIPTION]] - an ELF linked at 0 with --emit-relocs as an
AmigaDOS load file of one hunk: code and data, 32-bit relocations. A
program's resources (tools/mkres.py) are appended with "W68E" and their
offset, before it a description ("W68D" and 60 bytes: a screen saver's name). BSS is in the hunk's size (AmigaDOS clears nothing we count on:
the start-up does)."""
import struct,sys
d=open(sys.argv[1],'rb').read()
shoff,=struct.unpack_from('>I',d,32); shn,shstr=struct.unpack_from('>HH',d,48)
S=[struct.unpack_from('>10I',d,shoff+i*40) for i in range(shn)]
img=bytearray(); top=0; rel=set()
for s in S:
    if s[2]&2 and s[5]:
        top=max(top,s[3]+s[5])
        if s[1]!=8:
            if len(img)<s[3]+s[5]: img+=bytes(s[3]+s[5]-len(img))
            img[s[3]:s[3]+s[5]]=d[s[4]:s[4]+s[5]]
for s in S:
    if s[1]==4 and S[s[7]][2]&2:
        sym=S[s[6]]
        for o in range(s[4],s[4]+s[5],12):
            a,i,ad=struct.unpack_from('>IIi',d,o); t=i&255
            shndx,=struct.unpack_from('>H',d,sym[4]+(i>>8)*16+14)
            if t==1:
                if shndx==0xFFF1: continue
                assert not a&1,hex(a); rel.add(a)
            elif t in(4,5,6,0) or shndx==0xFFF1: pass
            else: raise SystemExit(f'reloc type {t} at {a:x}')
while len(img)&3: img.append(0)
n=len(img)//4; tot=(top+3)//4
o=struct.pack('>8I',0x3F3,0,1,0,0,tot,0x3E9,n)+img
r=sorted(rel)
if r:
    o+=struct.pack('>I',0x3EC)
    for i in range(0,len(r),60000):
        k=r[i:i+60000]; o+=struct.pack('>II',len(k),0)+struct.pack(f'>{len(k)}I',*k)
    o+=struct.pack('>I',0)
o+=struct.pack('>I',0x3F2)
if len(sys.argv)>3:
    res=open(sys.argv[3],'rb').read(); off=len(o); o+=res
    o+=bytes(-len(o)&3)
    if len(sys.argv)>4: o+=b'W68D'+sys.argv[4].encode('latin-1').ljust(60,b'\0')
    o+=struct.pack('>4sI',b'W68E',off)
open(sys.argv[2],'wb').write(o)
print(f'{sys.argv[2]}: {len(img)} bytes, {top-len(img)} bss, {len(r)} relocs')

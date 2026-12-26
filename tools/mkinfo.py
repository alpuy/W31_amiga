# mkinfo.py OUT tool|drawer - a Workbench icon: a small window, four colours
import struct,sys
out,kind=sys.argv[1:3]; W,H=48,30
px=[[0]*W for _ in range(H)]
def box(x0,y0,x1,y1,c):
    for y in range(y0,y1):
        for x in range(x0,x1): px[y][x]=c
box(4,2,44,28,1); box(5,3,43,27,2); box(5,3,43,8,3); box(5,8,43,9,1); box(7,5,11,6,2)
if kind=='tool':
    for i,(x,y) in enumerate(((9,11),(25,11),(9,19),(25,19))): box(x,y,x+14,y+6,1); box(x+1,y+1,x+13,y+5,3 if i in(0,3) else 0)
else:
    box(10,13,38,24,1); box(11,14,37,23,3); box(10,11,20,13,1); box(21,18,27,19,2)
wb=(W+15)//16*2; data=b''
for p in range(2):
    for y in range(H):
        v=0
        for x in range(W): v=v<<1|(px[y][x]>>p&1)
        data+=v.to_bytes(wb,'big')
g=struct.pack('>IhhHHHHHIIIIIHI',0,0,0,W,H,4|0,3,1,1,0,0,0,0,0,1)
d=kind=='drawer'
o=struct.pack('>HH',0xE310,1)+g+struct.pack('>BxIIIIIII',2 if d else 3,0,0,0x80000000,0x80000000,1 if d else 0,0,0 if d else 8192)
if d: o+=struct.pack('>hhhhBBIIIIIIIhhHHH',20,20,360,120,255,255,0,0x0240027F,0,0,0,0,0,90,40,65535,65535,1)+struct.pack('>ii',0,0)
o+=struct.pack('>hhhhhIBBI',0,0,W,H,2,1,3,0,0)+data
if d: o+=struct.pack('>IH',1,1)
open(out,'wb').write(o)

# mkico.py OUT drawer|tool|project - File Manager's pictures for what has no icon of its own (32 x 32, VGA's colours)
import struct,sys
out,kind=sys.argv[1:3]; N=32; px=[[-1]*N for _ in range(N)]
K,Y,O,W,G,D,B,C=0,14,6,15,7,8,1,11      # black yellow olive white grey dark blue cyan
VGA=[(0,0,0),(0,0,128),(0,128,0),(0,128,128),(128,0,0),(128,0,128),(128,128,0),(192,192,192),(128,128,128),(0,0,255),(0,255,0),(0,255,255),(255,0,0),(255,0,255),(255,255,0),(255,255,255)]
def box(a,b,c,d,v):
    for y in range(b,d):
        for x in range(a,c): px[y][x]=v
if kind=='drawer':
    box(3,6,14,9,K); box(4,7,13,9,Y); box(2,9,30,27,K); box(3,10,29,26,Y); box(3,10,29,11,W); box(3,10,4,26,W)
    box(4,25,29,26,O); box(28,11,29,26,O); box(3,27,31,28,D); box(30,10,31,28,D)
elif kind=='floppy':
    box(4,3,28,29,K); box(5,4,27,28,B); box(9,4,23,13,G); box(17,5,21,12,K); box(8,16,24,28,W); box(9,19,23,20,D); box(9,22,23,23,D); box(9,25,23,26,D); box(5,29,29,30,D); box(28,5,29,30,D)
elif kind=='disk':
    box(1,10,31,24,K); box(2,11,30,23,G); box(2,11,30,12,W); box(2,11,3,23,W); box(3,22,30,23,D); box(29,12,30,23,D)
    box(5,15,20,16,D); box(5,17,20,18,D); box(5,19,20,20,D); box(24,18,27,20,K); box(25,18,27,19,10); box(2,24,32,25,D)
elif kind=='screen':
    box(2,3,30,25,K); box(3,4,29,24,G); box(3,4,29,5,W); box(3,4,4,24,W); box(5,6,27,21,K); box(6,7,26,20,B)
    box(8,9,18,16,K); box(9,10,17,15,W); box(9,10,17,11,C); box(23,9,24,18,Y)      # a window, an arrow up and down
    for i in range(3): box(23-i,9+i,24+i,10+i,Y); box(23-i,17-i,24+i,18-i,Y)
    box(24,22,27,23,10); box(12,25,20,27,D); box(8,27,24,29,G); box(8,29,24,30,K)
elif kind=='pdf':                       # a page with text and a red band, a lens
    box(5,1,25,29,K); box(6,2,24,28,W); box(25,3,26,30,D); box(7,29,26,30,D); box(6,4,18,10,4+8); box(3,4,6,10,4+8); box(3,3,18,4,K); box(3,10,18,11,K); box(2,4,3,10,K)
    for x,g in((4,('111','101','111','100','100')),(8,('110','101','101','101','110')),(12,('111','100','110','100','100'))):
        for y,r in enumerate(g):
            for i,b in enumerate(r):
                if b=='1': box(x+i,5+y,x+i+1,6+y,W)
    for y in range(13,27,2): box(8,y,22 if y%4==1 else 19,y+1,B)
    box(17,15,25,23,K); box(16,17,26,21,K); box(18,16,24,22,C); box(17,17,25,21,C); box(19,17,21,18,W)
    for i in range(7): box(24+i,21+i,26+i,24+i,K)
elif kind=='tool':
    box(2,5,30,28,K); box(3,6,29,27,W); box(3,6,29,11,B); box(3,11,29,12,K); box(4,7,8,10,G); box(5,8,7,9,K); box(24,7,28,10,G); box(25,8,27,9,K)
    for x,y,c in((6,15,C),(18,15,Y),(6,21,G),(18,21,C)): box(x,y,x+8,y+4,K); box(x+1,y+1,x+7,y+3,c)
    box(3,28,31,29,D); box(30,6,31,29,D)
else:
    box(6,2,26,30,K); box(7,3,25,29,W); box(26,4,27,31,D); box(7,30,27,31,D)
    for i in range(7):
        for x in range(19+i,27): px[2+i][x]=-1
        px[2+i][19+i]=K; box(19,2+i,19+i,3+i,G) if i else None
    box(19,8,26,9,K); box(19,2,20,9,K)
    for y in range(8 if 0 else 11,27,3): box(9,y,23 if y<24 else 17,y+1,B)
    box(9,5,17,6,B); box(9,8,17,9,B)
xm=b''.join(bytes(max(r[x],0)<<4|max(r[x+1],0) for x in range(0,N,2)) for r in px[::-1])
am=b''.join(int(''.join('1' if v<0 else '0' for v in r),2).to_bytes(4,'big') for r in px[::-1])
im=struct.pack('<IiiHHIIiiII',40,N,2*N,1,4,0,len(xm)+len(am),0,0,0,0)+b''.join(bytes((b,g,r,0)) for r,g,b in VGA)+xm+am
open(out,'wb').write(struct.pack('<HHH',0,1,1)+struct.pack('<BBBBHHII',N,N,16,0,0,0,len(im),22)+im)

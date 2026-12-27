# mkdither.py OUT - PDF Viewer's 256 colours (core/rast.c's: a 6x6x6 cube and 40 greys) as dots of VGA's 16, 4 by 4
import sys
V=[(0,0,0),(128,0,0),(0,128,0),(128,128,0),(0,0,128),(128,0,128),(0,128,128),(192,192,192),(128,128,128),(255,0,0),(0,255,0),(255,255,0),(0,0,255),(255,0,255),(0,255,255),(255,255,255)]
pal=eval(sys.argv[2])
bay=[0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5]
W=(3,6,1)
def d(a,b): return sum(w*(x-y)**2 for w,x,y in zip(W,a,b))
out=[]
for c in pal:
    best=None
    for i in range(16):
        for j in range(i,16):
            for k in range(0 if i!=j else 16,17):
                m=[(a*k+b*(16-k))/16 for a,b in zip(V[i],V[j])]
                e=d(m,c)+d(V[i],V[j])*k*(16-k)/256*.12
                if best is None or e<best[0]: best=(e,i,j,k)
    e,i,j,k=best
    if sum(V[i])>sum(V[j]): i,j,k=j,i,16-k        # the darker first
    out.append([i if bay[n]<k else j for n in range(16)])
f=open(sys.argv[1],'w'); f.write('/* dither.h - made by tools/mkdither.py: a colour\'s 4 rows of 4 dots */\nstatic const BYTE dith[256][16] = {\n')
for o in out: f.write('    { '+','.join(map(str,o))+' },\n')
f.write('};\n')

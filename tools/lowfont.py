#!/usr/bin/env python3
"""lowfont OUTDIR W16DIR - w16's fonts for a screen of half the lines (pixels
twice as high as wide, 96 x 48 dots an inch): the same widths, the rows
cut. A glyph's bands (accents, above the x height, the x height, below the
line) each get their new number of rows, the same in all of a font's
letters, and in each band the rows most like a neighbour go."""
import sys,os
W=sys.argv[2]; sys.path.insert(0,W+'/tools')
import fontc
def ham(a,b): return sum(x!=y for x,y in zip(a,b))
def pick(rows,m):
    n=len(rows)
    if m>=n: return rows+[rows[-1]]*0
    if m<=0: return []
    INF=1e9
    def gap(a,b):                       # rows dropped between the kept a and b
        c=0
        for r in range(a+1,b):
            k=[ham(rows[r],rows[q]) for q in (a,b) if 0<=q<n]
            c+=min(k)+.01*(b-a)
        return c
    best=[[(INF,None)]*(m+1) for _ in range(n)]
    for i in range(n):
        best[i][1]=(gap(-1,i),None)
        for j in range(2,m+1):
            best[i][j]=min(((best[p][j-1][0]+gap(p,i),p) for p in range(i)),key=lambda t:t[0],default=(INF,None))
    e=min(range(n),key=lambda i:best[i][m][0]+gap(i,n))
    k=[]; j=m
    while e is not None: k.append(e); e=best[e][j][1]; j-=1
    return [rows[i] for i in reversed(k)]
def span(f,c):
    r=[i for i,x in enumerate(f.glyphs[c].rows) if '#' in x]
    return r[0],r[-1]+1
def low(src,small=False):
    f=fontc.Font(src); h=f.hdr; H=h['height']
    if H<=6: h['vertres']=48; return f  # (as they are: nothing to cut)
    if h['face']=='Terminal': top,x=span(f,0x48)[0],span(f,0x78)[0]; base=span(f,0x48)[1]
    elif h['face']=='Symbol': top,x,base=span(f,0x48)[0],span(f,0x6B)[0],span(f,0x48)[1]
    else: top,x,base=span(f,0x48)[0],span(f,0x78)[0],span(f,0x48)[1]
    z=[top,x-top,base-x,H-base]
    big=h['points']>10 and H>16
    n=[round(z[0]/2) if big else 0, max(2 if z[1]>1 else z[1],round(z[1]/2)), max(min(5,z[2]),round(z[2]/2)), max(1 if z[3] else 0,round(z[3]/2))]
    if h['face'] in ('System','MS Serif') and not big and z[3]>2: n[3]=2
    for c,g in f.glyphs.items():
        r=g.rows; out=[]; p=0
        if not r[0] : g.rows=['']*sum(n); continue
        for i,(a,b) in enumerate(zip(z,n)):
            band=r[p:p+a]; p+=a
            if i==0 and b==0:
                acc=band; continue
            if i==0: acc=[]
            k=pick(band,b)
            if i==1 and any('#' in q for q in acc):
                # accents over a letter: into the first row, the letter's below
                a2=[q for q in acc if '#' in q]
                k[0]=min(a2,key=lambda q:q.count('#')) if not any('#' in q for q in band) or len(k)>1 else k[0]
            out+=k
        g.rows=out
    h['height']=sum(n); h['ascent']=sum(n[:3]); h['vertres']=48
    h['internal-leading']=max(0,h['height']-max(1,round(h['points']*48/72)))
    h['external-leading']=0
    return f
SETS={
 'VGASYS':[(31,'vgasys')],'VGAFIX':[(31,'vgafix')],'VGAOEM':[(30,'vgaoem')],
 'SSERIFE':[(84+i,'sserife%d'%p) for i,p in enumerate((8,10,12,14,18,24))],
 'COURE':[(90+i,'coure%d'%p) for i,p in enumerate((10,12,15))],
 'SERIFE':[(78+i,'serife%d'%p) for i,p in enumerate((8,10,12,14,18,24))],
 'SYMBOLE':[(1+i,'symbole%d'%p) for i,p in enumerate((8,10,12,14,18,24))],
 'SMALLE':[(1+i,p) for i,p in enumerate(('smalle2','smalle3','smalle4','smalle5','smalle6','smalle7','serife6','serife7'))]}
if __name__=='__main__':
    out=sys.argv[1]; os.makedirs(out,exist_ok=True)
    for k,v in SETS.items():
        fs=[(i,low('%s/fonts/%s.txt'%(W,p))) for i,p in v]
        print(k,' '.join('%d:%d' % (f.hdr['points'],f.hdr['height']) for _,f in fs))
        open('%s/%s.FON'%(out,k),'wb').write(fontc.fon([(i,f.fnt()) for i,f in fs],k,'FONTRES 200,96,48 : %s (low)'%k,{'_version':'3.10.0.103','FileDescription':k},9 if k=='SMALLE' else 4,{}))

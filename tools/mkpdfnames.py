# mkpdfnames.py OUT - glyph names: PDF's encodings, CFF's standard strings, and their Unicode (Adobe Glyph List)
import sys
from reportlab.pdfbase import _fontdata as F
from fontTools import agl
from fontTools.cffLib import cffStandardStrings as S
E=[list(F.encodings[n+'Encoding']) for n in('Standard','WinAnsi','MacRoman','Symbol','ZapfDingbats')]
E[1][0xA0]='space'; E[1][0xAD]='hyphen'
for i in range(127,256):
    if not E[1][i]: E[1][i]='bullet'
names=list(S)                       # the first 391 are CFF's, in its order
idx={n:i for i,n in enumerate(names)}
def add(n):
    if n not in idx: idx[n]=len(names); names.append(n)
for e in E:
    for n in e:
        if n: add(n)
ok=lambda u:u<0x250 or 0x370<=u<0x3D7 or 0x400<=u<0x460 or 0x2010<=u<0x2300 or 0x25A0<=u<0x2670 or 0xFB00<=u<0xFB05
for n,u in agl.AGL2UV.items():
    if ok(u) and not n.startswith('afii'): add(n)
Z=agl._zapfDingbats2uv if hasattr(agl,'_zapfDingbats2uv') else {}
zd=dict(getattr(agl,'ZDGL2UV',{}) or {})
def uni(n):
    u=agl.AGL2UV.get(n) or zd.get(n)
    if not u:
        t=agl.toUnicode(n) or agl.toUnicode(n,isZapfDingbats=True); u=ord(t[0]) if t else 0
    return u
o=open(sys.argv[1],'w'); w=o.write
w('/* names.h - made by tools/mkpdfnames.py */\n#define NNAMES %d\n#define NSTD 391\nstatic const char pool[] =\n'%len(names))
off=[];p=0
for i in range(0,len(names),8): w('    "'+''.join(n+'\\000' for n in names[i:i+8])+'"\n')
w('    ;\nstatic const unsigned short nuni[NNAMES] = {\n')
for i in range(0,len(names),16): w('    '+','.join(str(uni(n)) for n in names[i:i+16])+',\n')
w('};\nstatic const unsigned short encs[5][256] = {     /* name + 1 */\n')
for e in E: w('    { '+',\n      '.join(','.join(str(idx[n]+1) if n else '0' for n in e[i:i+16]) for i in range(0,256,16))+' },\n')
w('};\n'); print(len(names),sum(len(n)+1 for n in names),[n for n in names if not uni(n)][:20])

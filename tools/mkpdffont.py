# mkpdffont.py OUT - PDF Viewer's fonts (PDFVIEW.FNT): Liberation (OFL 1.1) cut to the
# characters of Western and Greek texts, renamed as its licence asks, and DejaVu's dingbats and symbols
import sys,struct,io
from fontTools import subset,ttLib
D='/usr/share/fonts/truetype/'
sys.path.insert(0,'tools')
from fontTools import agl
from reportlab.pdfbase import _fontdata as F
u=set(range(32,127))|set(range(160,384))|{0x192,0x2C6,0x2C7,0x2D8,0x2D9,0x2DA,0x2DB,0x2DC,0x2DD,0x2013,0x2014,0x2018,0x2019,0x201A,0x201C,0x201D,0x201E,0x2020,0x2021,0x2022,0x2026,0x2030,0x2039,0x203A,0x20AC,0x2122,0x2212,0x2126,0x2206,0x2260,0x2264,0x2265,0x221E,0xFB01,0xFB02}
g=set(range(0x386,0x3CF))
sym={agl.AGL2UV.get(n,0) for n in F.encodings['SymbolEncoding'] if n}|{0x3A9}
def zu(n):
    t=agl.toUnicode(n,isZapfDingbats=True); return ord(t[0]) if t else 0
sym|={zu(n) for n in F.encodings['ZapfDingbatsEncoding'] if n}|{0x25A0,0x25A1,0x25CF,0x25CB,0x2610,0x2611,0x2612,0x2713,0x2714}|set(range(32,127))
def cut(path,chars,name):
    o=subset.Options(); o.hinting=False; o.layout_features=[]; o.name_IDs=[]; o.notdef_outline=True; o.glyph_names=False; o.legacy_kern=False
    o.drop_tables+=['GPOS','GSUB','GDEF','kern','gasp','OS/2','post','DSIG','FFTM','meta','PfEd']
    f=ttLib.TTFont(path); s=subset.Subsetter(o); s.populate(unicodes=chars); s.subset(f)
    f['name'].names=[]
    for i,t in((0,'See PDFVIEW.TXT'),(1,name)): f['name'].setName(t,i,3,1,0x409)
    b=io.BytesIO(); f.save(b); return b.getvalue()
out=[]
for k in('Sans','Serif','Mono'):
    for s in('Regular','Bold','Italic','BoldItalic'): out.append(cut(f'{D}liberation/Liberation{k}-{s}.ttf',u|g,'W31 '+k))
out.append(cut(D+'dejavu/DejaVuSans.ttf',sym,'W31 Symbols'))
h=struct.pack('>4sI',b'W31F',len(out)); p=8+8*len(out); body=b''
for b in out: b+=b'\0'*(-len(b)%4); h+=struct.pack('>II',p+len(body),len(b)); body+=b
open(sys.argv[1],'wb').write(h+body); print([len(b) for b in out],len(h+body))

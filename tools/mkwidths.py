# mkwidths.py OUT - the advances of PDF's standard fonts (Adobe's metrics, as ReportLab has them), Windows' characters 32-255
import sys
from reportlab.pdfbase import _fontdata as F
enc=list(F.encodings['WinAnsiEncoding']); sym=list(F.encodings['SymbolEncoding']); o=open(sys.argv[1],'w')
o.write('/* widths.h - made by tools/mkwidths.py: advances in 1/1000 em */\n#define W14_N 8\nstatic const unsigned short w14[W14_N][224] = {\n')
for n in ('Helvetica','Helvetica-Bold','Times-Roman','Times-Bold','Times-Italic','Times-BoldItalic','Symbol','ZapfDingbats'):
    w=F.widthsByFontGlyph[n]; e=sym if n=='Symbol' else list(F.encodings['ZapfDingbatsEncoding']) if n[0]=='Z' else enc
    r=[w.get(e[i] or '',0) or (350 if e is enc else 0) for i in range(32,256)]
    if e is enc: r[0xA0-32]=w['space']; r[0xAD-32]=w['hyphen']
    o.write('    { /* %s */\n'%n+''.join('        '+', '.join(map(str,r[i:i+16]))+',\n' for i in range(0,224,16))+'    },\n')
o.write('};\n')

#!/usr/bin/env python3
"""mkres NEFILE OUT [NEFILE2] - the resources of a Windows program, library or font
file (NE) as a "W68R" block with their numbers big-endian (68000 order)."""
import struct,sys
res=[]
def read(name,extra):
  global res
  d=open(name,'rb').read()
  ne,=struct.unpack_from('<I',d,0x3C)
  assert d[ne:ne+2]==b'NE'
  rt=ne+struct.unpack_from('<H',d,ne+0x24)[0]
  sh,=struct.unpack_from('<H',d,rt)
  p=rt+2
  def nm(v):
      if v&0x8000: return v&0x7FFF,None
      o=rt+v; return 0,d[o+1:o+1+d[o]]
  if struct.unpack_from('<H',d,ne+0x24)[0]!=struct.unpack_from('<H',d,ne+0x26)[0]:
    while True:
      t,n=struct.unpack_from('<HH',d,p)
      if not t: break
      p+=8
      for i in range(n):
          off,ln,fl,rid=struct.unpack_from('<4H',d,p); p+=12
          res.append(more(nm(t),nm(rid),d[off<<sh:(off<<sh)+(ln<<sh)]) if extra else (nm(t),nm(rid),d[off<<sh:(off<<sh)+(ln<<sh)]))
# a second file's: strings + 3200, dialogs + 1000, an icon's images + 500
def more(t,i,b):
    k=t[0]
    if k==14:
        b=bytearray(b)
        for n in range(struct.unpack_from('<H',b,4)[0]):
            o=6+14*n+12; struct.pack_into('<H',b,o,struct.unpack_from('<H',b,o)[0]+500)
        b=bytes(b)
    return t,(i[0]+{6:200,5:1000,3:500}.get(k,0),i[1]),b
read(sys.argv[1],False)
if len(sys.argv)>3: read(sys.argv[3],True)
class B:
    def __init__(s,b): s.b=bytearray(b); s.p=0
    def w(s): s.b[s.p:s.p+2]=s.b[s.p:s.p+2][::-1]; s.p+=2; return struct.unpack_from('>H',s.b,s.p-2)[0]
    def l(s): s.b[s.p:s.p+4]=s.b[s.p:s.p+4][::-1]; s.p+=4; return struct.unpack_from('>I',s.b,s.p-4)[0]
    def c(s): s.p+=1; return s.b[s.p-1]
    def s(s):
        while s.c(): pass
def dib(b):
    n=b.l()
    if n==40: b.l();b.l();b.w();b.w();[b.l() for _ in range(6)]
    elif n==12: b.w();b.w();b.w();b.w()
    else: print('dib header',n)
def font(b,o,full=True):
    b.p=o; ver=b.w(); b.l(); b.p=o+66
    for _ in range(7): b.w()
    b.p=o+83; b.w(); b.p=o+86; b.w(); b.w(); b.p=o+91; b.w(); b.w(); f,l=b.b[b.p],b.b[b.p+1]
    b.p=o+99; b.w(); b.l(); b.l()
    if not full: b.p=o+113; b.s(); b.s(); return
    b.l(); b.l()
    if ver>=0x300:
        b.p=o+118; b.l(); b.w();b.w();b.w(); b.l(); b.p=o+0x94
        for _ in range(l-f+2): b.w(); b.l()
    else:
        b.p=o+0x76
        for _ in range(l-f+2):
            b.w()
            b.w()
def menu(b,ln):
    b.w(); n=b.w(); b.p+=n
    def items():
        while True:
            f=b.w()
            if not f&0x10: b.w()
            b.s()
            if f&0x10: items()
            if f&0x80: return
    items()
def name(b):
    if b.b[b.p]==0xFF: b.p+=1; b.w()
    else: b.s()
def dialog(b):
    st=b.l(); n=b.c(); [b.w() for _ in range(4)]
    name(b); name(b); b.s()
    if st&0x40: b.w(); b.s()
    for _ in range(n):
        [b.w() for _ in range(5)]; b.l()
        if b.b[b.p]&0x80: b.p+=1
        else: b.s()
        name(b); k=b.c(); b.p+=k
def conv(t,data):
    b=B(data)
    if t==1: b.w();b.w();dib(b)
    elif t in(2,3): dib(b)
    elif t==4: menu(b,len(data))
    elif t==5: dialog(b)
    elif t==7:
        for _ in range(b.w()): b.w(); font(b,b.p,False)
    elif t==8: font(b,0)
    elif t==9:
        while b.p+5<=len(data):
            f=b.c(); b.w(); b.w()
            if f&0x80: break
    elif t in(12,14):
        b.w();b.w();n=b.w()
        for _ in range(n):
            if t==12: b.w();b.w()
            else: b.p+=4
            b.w();b.w();b.l();b.w()
    return bytes(b.b)
strs=bytearray(); ent=b''; body=b''
def st(x):
    global strs
    if x is None: return 0
    o=len(strs); strs+=x+b'\0'; return o
base=12+20*len(res)
tmp=[]
for (t,tn),(i,n),data in res:
    if t==15: continue
    tmp.append((t,i,st(tn),st(n),tn is not None,n is not None,conv(t,data)))
base=20*len(tmp)
while (base+len(strs)+12)&3: strs+=b'\0'
size=base+len(strs); off=12+size
for t,i,a,b_,ha,hb,data in tmp:
    # string offsets count from the table's start (after the 12-byte head)
    ent+=struct.pack('>HHIIII',t,i,base+a if ha else 0,base+b_ if hb else 0,off,len(data))
    body+=data+bytes(-len(data)&3); off=12+size+len(body)
open(sys.argv[2],'wb').write(b'W68R'+struct.pack('>HHI',len(tmp),0,size)+ent+strs+body)

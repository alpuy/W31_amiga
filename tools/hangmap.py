#!/usr/bin/env python3
"""hangmap FILE [N] - HANG.TXT (kernel/watch.h) with names for the addresses:
of the same build (build/w31amiga, build/*.elf). N: which report, -1 the last."""
import re,struct,sys,os,glob
def syms(p):
    d=open(p,'rb').read(); sh,=struct.unpack_from('>I',d,32); n,=struct.unpack_from('>H',d,48)
    S=[struct.unpack_from('>10I',d,sh+i*40) for i in range(n)]; r=[]
    for s in S:
        if s[1]==2:
            st=S[s[6]][4]
            for o in range(s[4],s[4]+s[5],16):
                a,v,z,i,_,x=struct.unpack_from('>IIIBBH',d,o)
                if i&15==2 and x: r.append((v,z,d[st+a:d.index(b'\0',st+a)].decode()))
    return sorted(r)
here=os.path.dirname(os.path.abspath(__file__))+'/../build/'
LVO={'exec':{318:'Wait',384:'WaitPort',474:'WaitIO',456:'DoIO',462:'SendIO',132:'Forbid',138:'Permit',198:'AllocMem',210:'FreeMem',564:'ObtainSemaphore',324:'Signal',480:'AbortIO',306:'SetSignal',468:'CheckIO',294:'FindTask'},
 'dos':{30:'Open',36:'Close',42:'Read',48:'Write',66:'Seek',84:'Lock',90:'UnLock',102:'Examine',108:'ExNext',114:'Info',198:'Delay',498:'CreateNewProc',660:'UnLockDosList',666:'AttemptLockDosList',690:'NextDosEntry',600:'GetProgramDir',420:'SameLock',192:'DateStamp'},
 'int':{414:'LockIBase',420:'UnlockIBase',450:'ActivateWindow',606:'OpenWindowTagList',72:'CloseWindow',252:'ScreenToFront'},'icon':{78:'GetDiskObject',90:'FreeDiskObject'},'gfx':{228:'WaitBlit',456:'OwnBlitter',462:'DisownBlitter'}}
t=open(sys.argv[1],encoding='latin-1').read()
reps=re.split(r'\n(?===== (?:asked|Windows))',t)[1:]
print(len(reps),'reports'); r=reps[int(sys.argv[2]) if len(sys.argv)>2 else -1]
h=lambda s:[int(x,16) for x in re.findall(r'\b[0-9A-F]{8}\b',s)]
base=h(re.search(r'base task.*',r)[0])[0]; libs=dict(zip(('exec','dos','int','gfx','icon','timer'),h(re.search(r'\nlibs.*',r)[0])))
main=syms(here+'w31amiga'); end=max(v+z for v,z,_ in main)
mods=[(base,end,main,'')]
for m in re.finditer(r'\nprogram (\S*) (.*(?:\n  .*)*)',r):
    v=h(m[2]); n=m[1].replace('\\','/').split('/')[-1].split('.')[0].lower(); f=here+{'pdfview':'pdfview'}.get(n,n)+'.elf'
    if os.path.exists(f): mods.append((v[0],v[1],syms(f),n+':'))
def name(a):
    for b,z,s,n in mods:
        if b<=a<b+z:
            o=a-b
            for v,l,x in reversed(s):
                if v<=o: return f'{n}{x}+{o-v:X}' if o<v+max(l,2) else None
def addrs(vs):      # every even offset: the stack holds words too
    d=b''.join(struct.pack('>I',v) for v in vs); i=0; o=[]
    while i<=len(d)-4:
        a,=struct.unpack_from('>I',d,i); x=name(a)
        if x and not x.endswith('+0'): o.append(f'{i:04X} {x}'); i+=4
        else: i+=2
    return o
in_=[]
for l in r.split('\n'):
    if l.startswith('c '):
        v=h(l+' '); print('  %-34s'%name(v[0]),next((k for k,b in libs.items() if b==v[1]),'%08X'%v[1]),LVO.get(next((k for k,b in libs.items() if b==v[1]),''),{}).get(v[2],-v[2]),'%X %X beat %X x%d %s'%(v[3],v[4],v[5],v[6],'' if v[7] else '<-- NOT BACK'))
    elif not l.startswith('  '): print(l) if l[:4] not in('Wind','====') or 1 else 0
for m in re.finditer(r'\ntask (.*) : (.*)\n((?:  .*\n)+)',r):
    x=addrs(h(m[3])); 
    if x: print('\n'+m[1],*x,sep='\n   ')
m=re.search(r"\nWindows' stack\n  (\S+) \n((?:  .*\n)+)",r)
print("\nWindows' stack from",m[1]); print(*addrs(h(m[2])),sep='\n')

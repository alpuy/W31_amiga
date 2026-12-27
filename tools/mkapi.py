#!/usr/bin/env python3
"""mkapi - joins the modules into one image and makes the API table.
Every module is linked alone (build/M.ro); its Windows exports keep their
names (DISPLAY's get DISP_), everything else is made local. Writes
build/api.c (names, ordinals, functions) and build/api.S (what programs
link with: one jump through the table for each function)."""
import re, subprocess, sys
O='/opt/m68k/bin/m68k-elf-'
import os
W=os.environ['W16']+'/docs/exports/'
MODS=['KERNEL','USER','GDI','DISPLAY','SYSTEM','KEYBOARD','MOUSE','SOUND','COMM','SHELL','COMMDLG','MMSYSTEM','PDFWRITE','AMIGAPRN']
RO={'USER':'user','GDI':'gdi','DISPLAY':'display','SHELL':'shelldll','COMMDLG':'commdlg','MMSYSTEM':'mmsystem','PDFWRITE':'pdfdrv','AMIGAPRN':'amiprn'}
DRV={'DISPLAY':'DISP_','PDFWRITE':'PDF_','AMIGAPRN':'PRN_'}      # drivers: every one has a BitBlt
KEEP={'gdi':['gdi_init','tt_pdf','gdi_setds'],'user':['user_init','user_setds','KBD_EVENT','MOUSE_EVENT_C','U_INITAPP','U_USERYIELD','U_SIGNALPROC','class_rebase','desk_icon'],
      'display':['disp_init',],'shelldll':['shell_setds','shell_init','amiga_icon_mem'],'commdlg':['commdlg_setds','cd_libmain'],
      'mmsystem':['wave_event','snd_event','wave_task_gone','snd_boot','snd_exit','snd_beep']}
EXTRA='''g_alloc64 lh_heapsize k_resfile k_resfile_free lh_alloc lh_realloc lh_free lh_lock lh_unlock lh_size lh_flags lh_countfree lh_handleof lh_init
at_add at_find at_delete at_name at_init at_handle mk_fp memcpy memmove memset k_log k_logx k_icmp k_getattr
GlobalHandlePtr k_nth_resource seg_limit task_exit dos_getdrive dos_setdrive dos_chdir dos_getcwd dos_getdta
dos_setdta dos_findfirst dos_findnext dos_unlink dos_rename dos_mkdir dos_rmdir dos_now dos_hm dos_sec dos_year
dos_md dos_wday dos_lasterr dos_free dos_label dos_setattr dos_ftime k_sys full_path long_path drive_cwd amiga_icon_mem desk_icon'''.split()
def nm(f,opt):
    o=subprocess.run([O+'nm']+opt+[f],capture_output=True,text=True,check=True).stdout
    return [l.split()[-1] for l in o.splitlines() if l.split()]
def exports(m):
    r=[]
    if m in DRV and m!='DISPLAY':
        return [(1,'BITBLT'),(2,'COLORINFO'),(3,'CONTROL'),(4,'DISABLE'),(5,'ENABLE'),(6,'ENUMDFONTS'),(7,'ENUMOBJ'),(8,'OUTPUT'),(9,'PIXEL'),(10,'REALIZEOBJECT'),(11,'STRBLT'),(12,'SCANLR'),(13,'DEVICEMODE'),(14,'EXTTEXTOUT'),(15,'GETCHARWIDTH'),(18,'SETATTRIBUTE'),(21,'SETDIBITSTODEVICE'),(28,'STRETCHDIBITS'),(90,'EXTDEVICEMODE'),(91,'DEVICECAPABILITIES')]
    for l in open(W+m+'.txt'):
        f=l.split()
        if f and f[0].isdigit(): r.append((int(f[0]),f[-1]))
    return r
local={'LocalAlloc','LocalReAlloc','LocalFree','LocalSize','LocalFlags','LocalLock','LocalUnlock','LocalHandle','LocalCompact','LocalShrink','AddAtom','FindAtom','DeleteAtom','GetAtomName','GetAtomHandle','InitAtomTable','K_LOCALCOUNTFREE','K_LOCALHEAPSIZE'}
table=[]           # (module, ordinal, Windows name, symbol)
defs={}
for m in MODS:
    if m in RO: defs[m]=set(nm(f'build/{RO[m]}.ro',['-g','--defined-only']))-local
kern=set(); 
for f in sys.argv[1:]: kern|=set(nm(f,['-g','--defined-only']))
byup={}
for m in RO:
    up={}
    for s in defs[m]: up.setdefault(s.upper(),s)
    byup[m]=up
kup={s.upper():s for s in kern}
missing=[]
PRE={'SYSTEM':'S_','KEYBOARD':'KB_','MOUSE':'MS_','SOUND':'SND_','COMM':'C_','KERNEL':'K_'}
for m in MODS:
    for o,n in exports(m):
        up=byup.get(m,kup)
        s=None
        for c in ((PRE[m]+n,n) if m in PRE else (n,'U_'+n,'G_'+n)) if n[0]!='_' else (n,n[1:],'K_'+n[1:]):
            c=c.upper()
            if c in up and up[c] not in local: s=up[c]; break
            if m=='USER' and c in kup and c in('WSPRINTF','WVSPRINTF'): s=kup[c]; break
        if not s: missing.append(m+'.'+n); continue
        table.append((m,o,n,s))
open('build/missing.txt','w').write('\n'.join(missing)+'\n')
# localize
gren={}
for l in open('src/user/user.lnk'):
    f=re.match(r'import (\S+) (\w+)\.(\d+)',l)
    if f and f[2] in('GDI','DISPLAY'): gren[f[1]]=(f[2],int(f[3]))
for m,ro in RO.items():
    keep=set(KEEP.get(ro,[]))|{s for mm,o,n,s in table if mm==m}
    args=[O+'objcopy',f'build/{ro}.ro',f'build/{ro}.lo']
    open(f'build/{ro}.keep','w').write('\n'.join(sorted(keep))+'\n')
    args.append(f'--keep-global-symbols=build/{ro}.keep')
    subprocess.run(args,check=True)
    ren=[]
    if m in DRV: ren=[(s,DRV[m]+s) for s in keep]
    if m=='USER':
        for a,(mm,o) in gren.items():
            t=[s for q,oo,n,s in table if q==mm and oo==o]
            if t: ren.append((a,('DISP_' if mm=='DISPLAY' else '')+t[0]))
            else: print('no',a,mm,o)
    if ren:
        open(f'build/{ro}.ren','w').write(''.join(f'{a} {b}\n' for a,b in ren))
        subprocess.run([O+'objcopy',f'--redefine-syms=build/{ro}.ren',f'build/{ro}.lo'],check=True)
# U_X, K_X, ...: also under the name the headers give (GetIconID)
hdr=''.join(open('include/'+h).read() for h in ('win16.h','shellapi.h','commdlg.h')) + ' GetIconID LoadIconHandler WNetGetConnection InitApp DragObject SysErrorBox IsWinOldApTask DragDetect GetFilePortName GetIconID WNetErrorText WNetAddConnection WNetCancelConnection GetExePtr UserYield RegisterShellHook GetTaskQueue GetTaskDS DirectResAlloc IsUserIdle GetDCEx GetInternalIconHeader DumpIcon RepaintScreen '
proper={w.upper():w for w in re.findall(r'\b[A-Z][A-Za-z0-9]*[a-z][A-Za-z0-9]*\b',hdr)}
allsym={s for _,_,_,s in table}|kern
alias={}
for m,o,n,s in table:
    p=proper.get(n)
    if p and p not in allsym and s!=p: alias[p]=s
open('build/alias.ld','w').write(''.join(f'{a} = {b};\n' for a,b in alias.items()))
rows=[]; seen=set()
for m,o,n,s in table: rows.append((n,DRV.get(m,'')+s,MODS.index(m)+1,o))
for e in EXTRA:
    if e in kern or any(e in k for k in KEEP.values()): rows.append((e,e,0,0))
    else: print('no extra',e)
with open('build/api.c','w') as f:
    f.write('typedef void (*VPROC)(void);typedef struct{const char*name;VPROC fn;unsigned short mod,ord;}APIENT;\n')
    for s in sorted({r[1] for r in rows}): f.write(f'extern void {s}();\n')
    f.write('const APIENT api_names[]={\n'+''.join(f'{{"{n}",{s},{m},{o}}},\n' for n,s,m,o in rows)+'};\n')
    f.write(f'const unsigned short api_count={len(rows)};\nconst VPROC api_table[]={{\n'+''.join(s+',\n' for n,s,m,o in rows)+'0};\n')
def al(s): return ''.join(f'\n\t.weak {a}\n{a}:' for a,b in list(alias.items())+[('K_'+s,s)]*s.startswith('dos_') if b==s)
# the programs' side: one section for each function so that only used ones are linked
with open('build/api.S','w') as f:
    for i,(n,s,m,o) in enumerate(rows):
        if s in seen or (m and MODS[m-1] in DRV): continue
        seen.add(s)
        f.write(f'\t.section .text.api_{s},"ax"\n\t.weak {s}\n{s}:{al(s)}\tmove.l w68_api,%a0\n\tmove.l %a0@({i*4}),%a0\n\tjmp %a0@\n')
print(len(rows),'functions;',len(missing),'ordinals not there (build/missing.txt)')

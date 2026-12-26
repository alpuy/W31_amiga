# sym.py ADDR... - names the addresses of the last run (log gives each program's place)
import sys,re,subprocess,bisect
import os
P=os.path.dirname(os.path.dirname(os.path.abspath(__file__)))+'/'
def syms(f,base=0):
    o=subprocess.run(['/opt/m68k/bin/m68k-elf-nm','-n',f],capture_output=True,text=True).stdout
    return [(int(l.split()[0],16)+base,l.split()[2]) for l in o.splitlines() if len(l.split())==3 and l.split()[1] in 'tTwW']
S=syms(P+'out/w31host')
log=open('log',errors='replace').read()
for n,a in re.findall(r'run \S*\\(\w+)\.EXE\n\s+image([0-9A-F]+)',log):
    S+=syms(P+f'build/{n.lower()}.elf',int(a,16))
S.sort(); K=[s[0] for s in S]
def nm(a):
    i=bisect.bisect(K,a)-1
    return '?' if i<0 or a-K[i]>0x8000 else f'{S[i][1]}+{a-K[i]:x}'
if __name__=='__main__':
    for a in sys.argv[1:]: print(a,nm(int(a,16)))

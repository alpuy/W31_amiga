import sys,collections; sys.argv,A=['x'],sys.argv
import os; H=os.path.dirname(os.path.abspath(__file__)); os.chdir(os.environ.get('TMPDIR','/tmp')+f'/w16amiga/p_{A[1]}'); sys.path.insert(0,H)
import sym
def load(n):
    d=collections.Counter()
    for l in open(f'../p_{n}/prof'):
        a,c=l.split(); d[sym.nm(int(a,16)).split('+')[0]]+=int(c)
    return d
d=load(A[1])
if len(A)>2: d.subtract(load(A[2]))
t=sum(d.values()); print('total',t)
for k,v in d.most_common(28): print(f'{v:9d} {100*v/t:5.1f}% {k}')

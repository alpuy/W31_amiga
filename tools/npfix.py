# wrap the operand of every "cast to pointer from a 16-bit integer" gcc names in NP0()
import re,sys,collections
w=collections.defaultdict(set)
for l in open('build/ck.txt'):
    m=re.match(r'(\S+?):(\d+):(\d+): warning: cast to pointer from integer',l)
    if m: w[m[1]].add((int(m[2]),int(m[3])))
def bal(s,i):
    d=0
    while True:
        c=s[i]
        if c in'([':d+=1
        if c in')]':
            d-=1
            if d==0:return i+1
        i+=1
for f,ps in w.items():
    if not f.startswith('src/'): continue
    t=open(f).read(); starts=[0]
    for m in re.finditer('\n',t): starts.append(m.end())
    for ln,col in sorted(ps,reverse=True):
        i=starts[ln-1]+col-1
        assert t[i]=='(',(f,ln,col,t[i:i+20])
        j=bal(t,i); k=j
        while t[k] in ' ':k+=1
        s=k
        while t[k]in'*&': k+=1
        while t[k]=='(' and re.match(r'\((WORD|UINT|HLOCAL|HWND)\)',t[k:]): k=bal(t,k)
        if t[k]=='(':k=bal(t,k)
        else:k+=re.match(r'\w+',t[k:]).end()
        while True:
            m=re.match(r'(->|\.)\w+',t[k:])
            if m:k+=m.end()
            elif t[k] in'([':k=bal(t,k)
            else:break
        t=t[:s]+'NP0('+t[s:k]+')'+t[k:]
    open(f,'w').write(t)

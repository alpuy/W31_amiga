#!/usr/bin/env python3
"""mkwav OUTDIR - Windows' sounds, made here from sines: 11025 Hz, 8 bits, mono."""
import math,struct,sys
R=11025
def note(b,at,f,dur,vol,tau,h=((1,1),(2,.35),(3,.12))):
    i0=int(at*R)
    for i in range(int(dur*R)):
        t=i/R; e=min(1,t/.004)*math.exp(-t/tau)*min(1,(dur-t)/.03)
        v=sum(a*math.sin(2*math.pi*f*k*t) for k,a in h)
        while len(b)<=i0+i: b.append(0.)
        b[i0+i]+=v*vol*e
BELL=((1,1),(2.76,.4),(5.4,.15))
S={}
b=[]; note(b,0,1318.5,.7,.6,.16,BELL); S['DING']=b
b=[]; [note(b,0,f,.9,.3,.28) for f in(196,233.1,293.7)]; S['CHORD']=b
b=[]; note(b,0,659.3,.35,.5,.12,BELL); note(b,.13,880,.6,.5,.18,BELL); S['QUESTION']=b
b=[]; note(b,0,784,.3,.5,.1); note(b,.12,784,.6,.5,.16); S['NOTIFY']=b
b=[]; [note(b,i*.14,f,1.6-i*.14,.3,.5) for i,f in enumerate((261.6,392,523.3,659.3,784))]; S['START']=b
b=[]; [note(b,i*.14,f,1.3-i*.14,.3,.4) for i,f in enumerate((784,659.3,523.3,392))]; S['EXIT']=b
for n,b in S.items():
    m=max(map(abs,b)); d=bytes(128+int(round(v/m*110)) for v in b); d+=b'\x80'*(len(d)&1)
    open(f'{sys.argv[1]}/{n}.WAV','wb').write(b'RIFF'+struct.pack('<I',36+len(d))+b'WAVEfmt '+struct.pack('<IHHIIHH',16,1,1,R,R,1,8)+b'data'+struct.pack('<I',len(d))+d)

# mkne.py OUT.EXE PICTURE - a Windows file with nothing but an icon (tools/mkico.py's), for mkres.py and mkgrp.py: a program w16 does not have
import struct,sys,subprocess,tempfile,os
t=tempfile.mktemp(); subprocess.check_call([sys.executable,os.path.join(os.path.dirname(__file__),'mkico.py'),t,sys.argv[2]])
d=open(t,'rb').read(); os.unlink(t); im=d[22:]
grp=struct.pack('<HHH',0,1,1)+struct.pack('<BBBBHHIH',32,32,16,0,1,4,len(im),1)
rt=64; n=2+(8+12)*2+2+1; ne=0x40
base=(ne+rt+n+15)//16*16+16; pad=lambda b:b+bytes(-len(b)%16)
im,grp2=pad(im),pad(grp)
r=struct.pack('<H',4)+struct.pack('<HHI',0x8003,1,0)+struct.pack('<6H',base>>4,len(im)>>4,0x1C10,0x8001,0,0)+struct.pack('<HHI',0x800E,1,0)+struct.pack('<6H',(base+len(im))>>4,len(grp2)>>4,0x1C30,0x8001,0,0)+struct.pack('<HB',0,0)
h=bytearray(64); h[0:2]=b'NE'; struct.pack_into('<HH',h,0x24,rt,rt+len(r)); struct.pack_into('<H',h,0x22,64); h[0x36]=2
z=bytearray(64); z[0:2]=b'MZ'; z[0x18]=0x40; struct.pack_into('<I',z,0x3C,ne)
f=bytes(z)+bytes(h)+r+b'\0\0\0'; f+=bytes(base-len(f)); open(sys.argv[1],'wb').write(f+im+grp2)

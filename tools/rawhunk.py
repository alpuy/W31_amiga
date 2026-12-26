import sys,struct,subprocess
b=open(sys.argv[1],'rb').read(); b+=b'\0'*(-len(b)%4); n=len(b)//4
open(sys.argv[2],'wb').write(struct.pack('>7I',0x3F3,0,1,0,0,n,0x3E9)+struct.pack('>I',n)+b+struct.pack('>I',0x3F2))

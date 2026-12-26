#!/usr/bin/env python3
# caption.py DIR OUT.mp4: doubles DIR/raw.mkv and writes the captions of DIR/cap.txt under it
import subprocess,sys
d,o=sys.argv[1:3]
c=[l.rstrip('\n').split('|',1) for l in open(d+'/cap.txt')]
f=['scale=1440:1136:flags=neighbor','pad=1440:1216:0:0:color=0x000080']
for i,(t,s) in enumerate(c):
    open(f'{d}/cap{i}.txt','w').write(s.replace('\\\\','\\').replace('raton','ratón'))
    e=c[i+1][0] if i+1<len(c) else '99999'
    f.append(f"drawtext=fontfile=/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf:textfile={d}/cap{i}.txt:expansion=none:fontcolor=white:fontsize=34:x=(w-tw)/2:y=1176-th/2:enable='gte(t,{t})*lt(t,{e})'")
subprocess.run(['ffmpeg','-loglevel','error','-y','-i',d+'/raw.mkv','-vf',','.join(f),'-c:v','libx264','-crf','20','-preset','veryfast','-pix_fmt','yuv420p','-movflags','+faststart',o],check=True)

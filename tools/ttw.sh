#!/bin/bash
# the widths of the TrueType fonts (.TTW), made by Windows itself on the PC
cd "$(dirname "$0")/.."; . tools/env.sh; P=$PWD
tools/app.sh ttwidth >/dev/null; mkdir -p build/ttw; mv hd/WINDOWS/TTWIDTH.EXE build/ttw/
one(){ R=$(mktemp -d); mkdir $R/d; cp -r $P/hd $R/c; cp $P/build/ttw/TTWIDTH.EXE $R/c/WINDOWS/; rm -f $R/c/WINDOWS/SYSTEM/*.TTW
  sed -i "s|^shell=.*|shell=TTWIDTH.EXE $1|" $R/c/WINDOWS/SYSTEM.INI; printf 'w 85000\n' > $R/script; cd $R
  timeout 90 qemu-m68k $P/out/w31host >log 2>&1; grep -q '^done=1' c/WINDOWS/WIN.INI && echo "$1 done" || echo "FAIL $1"
  cp c/WINDOWS/SYSTEM/*.TTW $P/hd/WINDOWS/SYSTEM/; cd $P; rm -r $R; }
for f in "Liberation Sans" "Liberation Serif" "Liberation Mono"; do one "$f" & done; wait

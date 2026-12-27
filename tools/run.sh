#!/bin/bash
# run.sh SCRIPT [SHELL] - runs the Linux test build on a copy of hd/
cd "$(dirname "$0")/.."; R=${RUN:-${TMPDIR:-/tmp}/w16amiga/run}; mkdir -p $R; rm -rf $R/c $R/*.ppm; cp -r hd $R/c; mkdir -p $R/d; cp $1 $R/script; [ -n "$LOW" ] && touch $R/low
sed -i "s/^shell=.*/shell=${2:-progman.exe}/" $R/c/WINDOWS/SYSTEM.INI
cd $R; timeout ${T:-120} qemu-m68k ${Q} $OLDPWD/out/w31host $2 > log 2>&1; echo "exit $?"; tail -${N:-30} log
for f in *.ppm; do [ -f $f ] && convert $f ${f%.ppm}.png; done; ls *.png 2>/dev/null

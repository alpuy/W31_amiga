#!/bin/bash
# draw.sh OUT.EXE - builds test/draw
cd "$(dirname "$0")/.."; . tools/env.sh; mkdir -p build/draw
./build.sh -DW68_APP -c test/draw/draw.c -o build/draw/draw.o 2>build/draw/log || { grep error: build/draw/log; exit 1; }
$LD -T crt/app.ld --gc-sections --emit-relocs --defsym=__stack_size=32768 --defsym=__heap_size=4096 -o build/draw.elf build/appstart.o build/appmain.o build/draw/draw.o build/md_app.o build/apistubs.o $LIBGCC 2>&1 | grep undefined
python3 -I tools/mkres.py $W16/build/w16/WINVER.EXE build/draw.res && python3 tools/mkhunk.py build/draw.elf $1 build/draw.res

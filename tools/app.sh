#!/bin/bash
# app.sh NAME [EXE] [STACK] - builds a program: src/NAME -> hd/WINDOWS/EXE.EXE
cd "$(dirname "$0")/.."; . tools/env.sh
n=$1; x=${2:-$(echo $n | tr a-z A-Z)}; st=${3:-32768}; mkdir -p build/$n hd/WINDOWS
ok=1; objs=
one(){ o=build/$2/$(basename $1 .c).o; [ $o -nt $1 ] && [ $o -nt include/win16.h ] && [ $o -nt include/dosapi.h ] && exit 0; ./build.sh -DW68_APP -Isrc/cpl -c $1 -o $o 2>$o.log || { rm -f $o; echo "FAIL $1"; grep -m6 error: $o.log; exit 1; }; }
[ -n "$(find src/$n include -name "*.h" -newer build/$n.elf 2>/dev/null)" ] && rm -f build/$n/*.o
export -f one
ls src/$n/*.c | xargs -P6 -I{} bash -c "one {} $n" || exit 1
case $n in progman|winfile) ./build.sh -c crt/dosfn.c -o build/dosfn.o 2>/dev/null; ./build.sh -DW68_APP -c crt/iconinfo.c -o build/iconinfo.o 2>build/iconinfo.log || { grep error build/iconinfo.log; exit 1; }; ./build.sh -DW68_APP -c crt/openwith.c -o build/openwith.o 2>build/openwith.log || { grep error build/openwith.log; exit 1; }; ./build.sh -DW68_APP -c crt/trash.c -o build/trash.o 2>build/trash.log || { grep error build/trash.log; exit 1; }; ./build.sh -DW68_APP -c crt/apps.c -o build/apps.o 2>build/apps.log || { grep error build/apps.log; exit 1; }; objs="build/dosfn.o build/iconinfo.o build/openwith.o build/trash.o build/apps.o";; control) for f in cplutil arrow; do ./build.sh -DW68_APP -Isrc/cpl -c src/cpl/$f.c -o build/cpl_$f.o 2>build/cpl_$f.log || { grep error build/cpl_$f.log; exit 1; }; objs="$objs build/cpl_$f.o"; done;; pbrush|write|cardfile|soundrec) $CC -m68020 -c crt/olestub.S -o build/olestub.o; objs=build/olestub.o;; esac
if [ -d src/$n/core ]; then     # PDF Viewer's engine: 32-bit int
  mkdir -p build/$n/core
  core(){ o=build/pdfview/core/$(basename $1 .c).o; [ -n "$(find src/pdfview/core src/pdfview/pdfcore.h -name '*.h' -newer $o 2>/dev/null)" ] || [ ! -f $o ] || [ $1 -nt $o ] || exit 0; $CC -m68020 -msoft-float -O2 -ffreestanding -fno-builtin -fwrapv -funsigned-char -fno-strict-aliasing -fomit-frame-pointer -fno-common -std=gnu99 -Isrc/pdfview/core/sys -w -c $1 -o $o 2>$o.log || { rm -f $o; echo "FAIL $1"; grep -m6 error: $o.log; exit 1; }; $T-objcopy --redefine-sym memcpy=pd_memcpy --redefine-sym memset=pd_memset --redefine-sym memmove=pd_memmove --redefine-sym memcmp=pd_memcmp $o; }      # (the others' int is 16 bits)
  export -f core; export CC T
  ls src/$n/core/*.c | xargs -P6 -I{} bash -c "core {}" || exit 1
  for f in src/$n/core/*.c; do objs="$objs build/$n/core/$(basename $f .c).o"; done
fi
for f in src/$n/*.c; do objs="$objs build/$n/$(basename $f .c).o"; done
$LD -T crt/app.ld --gc-sections --emit-relocs --defsym=__stack_size=$st --defsym=__heap_size=4096 -o build/$n.elf build/appstart.o build/appmain.o $objs build/md_app.o build/apistubs.o $LIBGCC > build/$n.link 2>&1
if grep -q 'undefined\|multiple' build/$n.link; then echo "LINK $n"; grep -oE "(undefined reference to|multiple definition of) .*" build/$n.link | sort | uniq -c; exit 1; fi
r=build/$n.res
s=$W16/build/w16/$x.EXE; [ -f $s ] || s=$W16/build/dos/$x.EXE
[ -f $s ] || { mkdir -p build/ne; s=build/ne/$x.EXE; python3 tools/mkne.py $s pdf; }
python3 -I tools/mkres.py $s $r || exit 1
python3 tools/mkhunk.py build/$n.elf hd/WINDOWS/$x.EXE $r

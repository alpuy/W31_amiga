#!/bin/bash
# savers.sh - the screen savers: src/scrnsave -> hd/WINDOWS/*.SCR
cd "$(dirname "$0")/.."; . tools/env.sh; mkdir -p build/scrnsave hd/WINDOWS; b=build/scrnsave
one(){ o=build/scrnsave/$(basename $1 .c).o; ./build.sh -DW68_APP -Isrc/scrnsave -c $1 -o $o 2>$o.log || { echo "FAIL $1"; grep -m6 error: $o.log; exit 1; }; }
export -f one; ls src/scrnsave/*.c | xargs -P4 -I{} bash -c 'one {}' || exit 1
sv(){ x=$1 d=$2; shift 2; o=; for f; do o="$o $b/$f.o"; done
 $LD -T crt/app.ld --gc-sections --emit-relocs --defsym=__stack_size=32768 --defsym=__heap_size=4096 -o $b/$x.elf build/appstart.o build/appmain.o $o build/md_app.o build/apistubs.o $LIBGCC > $b/$x.link 2>&1
 if grep -q 'undefined\|multiple' $b/$x.link; then echo "LINK $x"; grep -oE "(undefined reference to|multiple definition of) .*" $b/$x.link | sort | uniq -c; return 1; fi
 python3 -I tools/mkres.py $W16/build/w16/$x.SCR $b/$x.res && python3 tools/mkhunk.py $b/$x.elf hd/WINDOWS/$x.SCR $b/$x.res "SCRNSAVE : $d"; }
c="scrnsave pwenc"
sv SCRNSAVE "Blank Screen" blank; sv SSFLYWIN "Flying Windows" ssflywin $c; sv SSMARQUE "Marquee" ssmarque sscolor $c
sv SSMYST "Mystify" ssmyst sscolor $c; sv SSSTARS "Starfield Simulation" ssstars $c

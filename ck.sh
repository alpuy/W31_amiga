#!/bin/bash
cd /home/user/w31amiga/port
t(){ o=build/$(echo $1|tr / _).o; ./build.sh -Isrc/user -Idisplay -c $1 -o $o 2>$o.log || echo "FAIL $1"; }; export -f t
printf '%s\n' "$@" | xargs -P6 -I{} bash -c 't {}'
for f in "$@"; do cat build/$(echo $f|tr / _).o.log | grep -E 'error:|warning:'; done

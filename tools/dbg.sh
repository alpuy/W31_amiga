#!/bin/bash
# dbg.sh [gdb commands...] - the last run again under gdb, to its crash
R=${RUN:-/tmp/claude-0/s/132905175367/scratchpad/run}; cd $R; P=/home/user/w31amiga/port
timeout 100 qemu-m68k -g ${PORT:-1234} $P/out/w31host > log2 2>&1 &
sleep 0.6; a=(); y=(); while read n b; do y+=(-ex "add-symbol-file $P/build/$n.elf 0x$b"); done < <(python3 -c "import re;[print(n.lower(),a) for n,a in re.findall(r'run \S*\\\\(\w+)\.EXE\s+image([0-9A-F]+)',open('log',errors='replace').read())]"); for c in "$@"; do a+=(-ex "$c"); done
timeout 90 gdb-multiarch -q -batch -ex 'set arch m68k' -ex 'set pagination off' -ex "file $P/out/w31host" -ex 'target remote :'${PORT:-1234} "${y[@]}" -ex c -ex 'bt 14' -ex 'info registers' -ex 'x/6i $pc-6' "${a[@]}" 2>&1 | grep -v '^warning\|debuginfod' | tail -${N:-45}
kill %1 2>/dev/null

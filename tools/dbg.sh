#!/bin/bash
# dbg.sh [gdb commands...] - the last run again under gdb, to its crash
R=${RUN:-/tmp/claude-0/s/132905175367/scratchpad/run}; cd $R; P=/home/user/w31amiga/port
timeout 100 qemu-m68k -g 1234 $P/out/w31host > log2 2>&1 &
sleep 0.6; a=(); for c in "$@"; do a+=(-ex "$c"); done
timeout 90 gdb-multiarch -q -batch -ex 'set arch m68k' -ex 'set pagination off' -ex "file $P/out/w31host" -ex 'target remote :1234' -ex c -ex bt -ex 'info registers' -ex 'x/6i $pc-6' "${a[@]}" 2>&1 | grep -v '^warning\|debuginfod' | tail -${N:-45}
kill %1 2>/dev/null

#!/bin/bash
# watch.sh ADDR [BREAK] [gdb commands...] - who writes ADDR, after BREAK (task_main)
R=${RUN:-${TMPDIR:-/tmp}/w16amiga/run}; cd $R; P=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
a=$1; b=${2:-task_main}; shift 2; c=(); for x in "$@"; do c+=(-ex "$x"); done
timeout 100 qemu-m68k -g 1234 $P/out/w31host > log2 2>&1 &
sleep 0.6; timeout 95 gdb-multiarch -q -batch -ex 'set arch m68k' -ex 'set pagination off' -ex "file $P/out/w31host" -ex 'target remote :1234' -ex "break $b" -ex c "${c[@]}" -ex "watch *(int*)$a" $(for i in $(seq ${TIMES_:-30}); do echo -ex; echo c; done) -ex 'x/6i $pc-6' -ex bt 2>&1 | tail -${N:-40}
kill %1 2>/dev/null

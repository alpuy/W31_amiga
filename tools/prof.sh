#!/bin/bash
# prof.sh SCRIPT SHELL OUT - instructions by address of a run
P=/home/user/w31amiga/port; export RUN=/tmp/claude-0/s/132905175367/scratchpad/p_$3; T=1 $P/tools/run.sh $1 $2 >/dev/null 2>&1; cd $RUN
qemu-m68k -one-insn-per-tb -d exec,nochain -D /dev/fd/3 $P/out/w31host 3>&1 >/dev/null 2>log | $P/build/prof > prof

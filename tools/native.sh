#!/bin/bash
# the small Amiga programs written in assembly
cd "$(dirname "$0")/.."; . tools/env.sh
nat(){ $CC -m68020 -c $1 -o build/n.o && $T-objcopy -O binary -j .text build/n.o build/n.bin && python3 tools/rawhunk.py build/n.bin $2; }
mkdir -p build/wb extra
nat native/amishell.S hd/WINDOWS/AMISHELL.EXE; nat native/restart.S hd/WINDOWS/RESTART.EXE
nat test/loadwb.S build/wb/LoadWB; nat test/wbargs.S build/wb/WHDLoad; nat test/hello.S extra/Hello; nat test/visor.S build/wb/Visor
$CC -m68020 -Os -mpcrel -ffreestanding -fno-builtin -fomit-frame-pointer -nostdlib -Wl,-Ttext=0,-e,_start -o build/arr.elf native/arranque.c $LIBGCC 2>&1 | grep -v RWX
$T-objcopy -O binary build/arr.elf build/arr.bin && python3 tools/rawhunk.py build/arr.bin hd/Arranque
$CC -m68020 -Os -mpcrel -ffreestanding -fno-builtin -fomit-frame-pointer -nostdlib -Wl,-Ttext=0,-e,_start -o build/adfd.elf native/adfdisk.c $LIBGCC 2>&1 | grep -v RWX
$T-objcopy -O binary build/adfd.elf build/adfd.bin && python3 tools/rawhunk.py build/adfd.bin hd/WINDOWS/ADFDISK.EXE
$CC -m68020 -Os -mpcrel -ffreestanding -fno-builtin -fomit-frame-pointer -nostdlib -Wl,-Ttext=0,-e,_start -o build/at.elf test/apptest.c $LIBGCC 2>&1 | grep -v RWX
$T-objcopy -O binary build/at.elf build/at.bin && python3 tools/rawhunk.py build/at.bin build/wb/AppTest

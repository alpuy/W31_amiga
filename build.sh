#!/bin/bash
CC="m68k-linux-gnu-gcc -mshort -m68020 -Os -ffreestanding -fno-builtin -funsigned-char -fno-strict-aliasing -fomit-frame-pointer -fno-common -fno-pic -fno-pie -std=gnu89 -include /home/user/w31amiga/port/include/compat.h -I/home/user/w31amiga/port/include -Iinclude -I. -w -Wint-to-pointer-cast -Wpointer-to-int-cast -Wint-conversion"
exec $CC "$@"

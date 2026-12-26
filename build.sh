#!/bin/bash
P=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
exec /opt/m68k/bin/m68k-elf-gcc -g -mshort -m68020 -msoft-float ${OPT:--Os} -ffreestanding -fno-builtin -funsigned-char -fno-strict-aliasing -fomit-frame-pointer -fno-common -std=gnu89 -include $P/include/compat.h -I$P/include -Wimplicit-function-declaration -Wno-unknown-pragmas -Wno-attributes -Wno-discarded-qualifiers -Wno-multichar -Wno-pointer-sign -Wno-overflow -Wno-implicit-int -Wint-to-pointer-cast -Wpointer-to-int-cast -Wint-conversion -Wincompatible-pointer-types "$@"

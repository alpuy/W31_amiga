T=/opt/m68k/bin/m68k-elf; CC=$T-gcc; LD=$T-ld
LIBGCC=/opt/m68k/lib/gcc/m68k-elf/13.3.0/libgcc.a
W16=${W16:-$(cd "$(dirname "${BASH_SOURCE[0]}")/../../w16" 2>/dev/null && pwd)}
export W16

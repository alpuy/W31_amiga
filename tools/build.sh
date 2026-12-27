#!/bin/bash
# builds everything: build/ the objects, out/ the image's two forms
cd "$(dirname "$0")/.."; . tools/env.sh
set -o pipefail
comp(){ local o=build/$(echo $1|tr / _).o; if [ ! -f $o ] || [ $1 -nt $o ] || [ -n "$ALL" ]; then OPT=$(case $1 in display/*|src/gdi/*|src/user/*|kernel/mem.c|kernel/mfm.c|kernel/fat.c|src/shelldll/icon.c) echo -O2;; esac) ./build.sh -Isrc/user -Idisplay $2 -c $1 -o $o 2>$o.log || { echo "FAIL $1"; grep error $o.log|head -5; rm -f $o; }; fi; }
export -f comp
files(){ case $1 in gdi) ls src/gdi/*.c src/gdi/ttf/*.c;; display) ls display/*.c;; *) ls src/$1/*.c;; esac; }
rm -f build/*.ro
printf '%s\n' kernel/kern2.c kernel/mem.c kernel/drv.c $(ls kernel/amiga.c 2>/dev/null) kernel/fat.c kernel/mfm.c host/host.c $(files gdi) $(files user) $(files display) $(files shelldll) $(files commdlg) $(files mmsystem) $(files pdfdrv) $(files amiprn) | xargs -P6 -I{} bash -c 'comp {}'
$CC -m68020 -msoft-float -c kernel/switch.S -o build/switch.o
for m in gdi user display shelldll commdlg mmsystem pdfdrv amiprn; do
  mn=$m; [ $m = shelldll ] && mn=shell
  ./build.sh -DMODNAME=$mn -c kernel/moddata.c -o build/md_$m.o 2>/dev/null
  x=build/md_$m.o; case $m in display|pdfdrv|amiprn) x=;; esac
  $LD -r -o build/$m.ro $(for i in $(files $m); do echo build/$(echo $i|tr / _).o; done) $x || exit 1
done
K="build/kernel_kern2.c.o build/kernel_mem.c.o build/kernel_drv.c.o"
python3 tools/mkapi.py $K || exit 1
$CC -m68020 -msoft-float -Os -fno-builtin -w -c build/api.c -o build/api.o
$CC -m68020 -msoft-float -c build/api.S -o build/apistubs.o
./build.sh -c crt/appmain.c -o build/appmain.o 2>/dev/null; $CC -m68020 -msoft-float -c crt/appstart.S -o build/appstart.o
./build.sh -DMODNAME=app -DAPPDATA -c kernel/moddata.c -o build/md_app.o 2>/dev/null
L="$K build/switch.o build/api.o build/gdi.lo build/user.lo build/display.lo build/shelldll.lo build/commdlg.lo build/mmsystem.lo build/pdfdrv.lo build/amiprn.lo"
echo "main: host"; $LD -T crt/main.ld build/alias.ld --defsym=BASE=0x01000000 -o out/w31host build/host_host.c.o $L $LIBGCC -Map build/host.map 2>&1 | grep -v 'RWX\|missing .note\|NOTE' | sort | uniq | head -${ERR:-40}
[ -f build/kernel_amiga.c.o ] && { echo "main: amiga"; $LD -T crt/main.ld build/alias.ld --defsym=BASE=0 --emit-relocs -o build/w31amiga build/kernel_amiga.c.o build/kernel_fat.c.o build/kernel_mfm.c.o $L $LIBGCC -Map build/amiga.map 2>&1 | grep -v 'RWX\|missing .note\|NOTE' | sort | uniq | head -20; python3 tools/mkhunk.py build/w31amiga out/Win; python3 tools/clobber.py build/w31amiga | grep -v '^0 found'; }
true

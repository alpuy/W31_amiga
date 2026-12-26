#!/bin/bash
# bench.sh NAME MODE [WIN] - test/draw's timings in FS-UAE, cycle exact
# (68EC020 at 14 MHz, 8 MB Fast): MODE is SYSTEM.INI's Blitter=. UAE: more
# settings. SEED: the random drawing instead (SHOT=1 keeps the screen). The times: bench/NAME.txt under TMPDIR
cd "$(dirname "$0")/.."; W=${TMPDIR:-/tmp}/w16amiga/bench; S=$W/$1; rm -rf $S; mkdir -p $S/hd/{S,C}; cp -r hd $S/hd/Windows31
cp ${3:-out/Win} $S/hd/Windows31/Win; tools/draw.sh $S/hd/Windows31/WINDOWS/DRAW.EXE >/dev/null || exit 1
I=$S/hd/Windows31/WINDOWS/SYSTEM.INI; sed -i 's/^shell=.*/shell=draw.exe/' $I; printf '\r\n[Amiga]\r\nBlitter=%s\r\n[Bench]\r\nTime=%s\r\nSeed=%s\r\nCount=%s\r\n' $2 $([ -n "$SEED" ] && echo 0 || echo 1) ${SEED:-1} ${COUNT:-1200} >> $I
printf 'CD SYS:Windows31\nWin\n' > $S/hd/S/Startup-Sequence
cat > $S/c.fs-uae <<C
[config]
amiga_model = A1200
accuracy = 1
kickstart_file = ${ROM:?set ROM to your Kickstart 3.1 file}
${FAST:-fast_memory = 8192}
hard_drive_0 = $S/hd
hard_drive_0_label = System
base_dir = $S/base
window_width = 720
window_height = 568
uae_cpu_speed = real
uae_cpu_compatible = true
uae_cpu_cycle_exact = true
uae_cpu_memory_cycle_exact = true
uae_blitter_cycle_exact = true
uae_cycle_exact = true
${UAE}
C
D=${DISP:-:70}; Xvfb $D -screen 0 800x640x24 >/dev/null 2>&1 & X=$!; sleep 1
DISPLAY=$D SDL_AUDIODRIVER=dummy LIBGL_ALWAYS_SOFTWARE=1 fs-uae $S/c.fs-uae > $S/log 2>&1 & F=$!
for i in $(seq ${T:-90}); do sleep 1; grep -q 'own work' $S/hd/Windows31/BENCH.TXT 2>/dev/null && break; [ -n "$SEED" ] && [ -f $S/hd/Windows31/DONE.TXT ] && sleep 2 && break; done
[ -n "$SHOT" ] && DISPLAY=$D import -window root $S/shot.png
kill $F $X 2>/dev/null; cp $S/hd/Windows31/BENCH.TXT $W/$1.txt 2>/dev/null; echo "$1 ${i}s"

#!/bin/bash
# uae.sh [SHELL.EXE] [SECONDS] [xdotool actions file] - runs the Amiga build on the user's Kickstart in FS-UAE
cd "$(dirname "$0")/.."; S=${RUN:-/tmp/claude-0/s/132905175367/scratchpad/uae}; mkdir -p $S; rm -rf $S/hd $S/*.png; mkdir -p $S/hd/S $S/hd/Windows31
cp -r hd/. $S/hd/Windows31/; cp out/Win $S/hd/Windows31/Win; [ -n "$1" ] && sed -i "s/^shell=.*/shell=$1/" $S/hd/Windows31/WINDOWS/SYSTEM.INI
echo > $S/hd/Windows31/DEBUG
[ -d extra ] && cp -r extra/. $S/hd/
printf "stack 8000\nLoadWB\n" > $S/hd/S/Startup-Sequence; cp build/wb/LoadWB $S/hd/; cp out/pkg/Windows31.info out/pkg/Windows31/Win.info $S/hd/; mv $S/hd/Win.info $S/hd/Windows31/
cat > $S/c.fs-uae <<C
[config]
amiga_model = A1200
accuracy = 0
kickstart_file = $(ls /root/.claude/uploads/*/*amiga-os-310-a1200.rom)
fast_memory = 8192
hard_drive_0 = $S/hd
hard_drive_0_label = System
audio_buffer_target_size = 40
window_width = 720
window_height = 568
fullscreen = 0
base_dir = $S/base
automatic_input_grab = 0
initial_input_grab = 0
joystick_port_1 = none
C
D=${DISP:-:77}; Xvfb $D -screen 0 800x640x24 >/dev/null 2>&1 & X=$!
sleep 1; DISPLAY=$D SDL_AUDIODRIVER=dummy LIBGL_ALWAYS_SOFTWARE=1 fs-uae $S/c.fs-uae > $S/fsuae.log 2>&1 & F=$!
export DISPLAY=$D
if [ -n "$3" ]; then . $3; else sleep ${2:-30}; import -window root $S/a.png; fi
kill $F $X 2>/dev/null; ls $S/*.png

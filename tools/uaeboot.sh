#!/bin/bash
# uaeboot.sh ACTIONS - a disk that starts in Windows, with the Amiga programs of $GAMES (a directory) on it, in FS-UAE
cd "$(dirname "$0")/.."; S=${RUN:-${TMPDIR:-/tmp}/w16amiga/boot}; mkdir -p $S; rm -rf $S/hd $S/*.png; mkdir -p $S/hd/{S,C,Windows31}
cp -r hd/. $S/hd/Windows31/; cp out/Win $S/hd/Windows31/; python3 tools/mkinfo.py $S/hd/Windows31/Win.info tool; python3 tools/mkinfo.py $S/hd/Windows31.info drawer
cp build/wb/LoadWB build/wb/WHDLoad $S/hd/C/; [ -n "$GAMES" ] && cp -r $GAMES/. $S/hd/; [ -n "$LOG" ] && echo > $S/hd/Windows31/DEBUG
printf '%b' "${BOOT:-CD SYS:Windows31\nWin\nCD SYS:\nLoadWB\n}" > $S/hd/S/Startup-Sequence
[ -n "$USERST" ] && printf '%b' "$USERST" > $S/hd/S/User-Startup
cat > $S/c.fs-uae <<C
[config]
amiga_model = A1200
accuracy = 0
kickstart_file = ${ROM:?set ROM to your Kickstart 3.1 file}
fast_memory = 8192
hard_drive_0 = ${HDF:-$S/hd}
hard_drive_0_label = System
audio_buffer_target_size = 40
window_width = 720
window_height = 568
fullscreen = 0
base_dir = $S/base
${UAE}
automatic_input_grab = ${GRAB:-0}
initial_input_grab = ${GRAB:-0}
joystick_port_1 = none
C
D=${DISP:-:77}; Xvfb $D -screen 0 800x640x24 >/dev/null 2>&1 & X=$!
sleep 1; DISPLAY=$D SDL_AUDIODRIVER=dummy LIBGL_ALWAYS_SOFTWARE=1 fs-uae $S/c.fs-uae > $S/fsuae.log 2>&1 & F=$!
export DISPLAY=$D
[ -n "$VIDEO" ] && { ffmpeg -loglevel error -y -f x11grab -draw_mouse 0 -framerate 25 -video_size 720x568 -i $D+40,36 -c:v libx264 -preset ultrafast -crf 14 $S/raw.mkv </dev/null 2>$S/ff.log & V=$!; }
. $1
[ -n "$V" ] && { kill -INT $V; wait $V; }
kill $F $X 2>/dev/null; ls $S/*.png

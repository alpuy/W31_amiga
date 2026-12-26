#!/bin/bash
# uae.sh [SHELL.EXE] [SECONDS] [xdotool actions file] - runs the Amiga build on the user's Kickstart in FS-UAE
cd "$(dirname "$0")/.."; S=${RUN:-${TMPDIR:-/tmp}/w16amiga/uae}; mkdir -p $S; rm -rf $S/hd $S/*.png; mkdir -p $S/hd/S $S/hd/Windows31
rm -rf $S/hd/Windows31; (cd $S/hd; lha xq $OLDPWD/out/Windows31-Amiga.lha 2>/dev/null || lha xq $P/out/Windows31-Amiga.lha); true

[ -d extra ] && cp -r extra/. $S/hd/
printf "stack 8000\nLoadWB\n" > $S/hd/S/Startup-Sequence; cp build/wb/LoadWB $S/hd/; true
cat > $S/c.fs-uae <<C
[config]
amiga_model = A1200
accuracy = 0
kickstart_file = ${ROM:?set ROM to your Kickstart 3.1 file}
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
[ -n "$VIDEO" ] && PRE=1
D=${DISP:-:77}; Xvfb $D -screen 0 800x640x24 >/dev/null 2>&1 & X=$!
sleep 1; DISPLAY=$D SDL_AUDIODRIVER=dummy LIBGL_ALWAYS_SOFTWARE=1 fs-uae $S/c.fs-uae > $S/fsuae.log 2>&1 & F=$!
export DISPLAY=$D
[ -n "$VIDEO" ] && { ffmpeg -loglevel error -y -f x11grab -draw_mouse 0 -framerate 25 -video_size 720x568 -i $D+${VX:-40},36 -c:v libx264 -preset ultrafast -crf 14 $S/raw.mkv </dev/null 2>$S/ff.log & V=$!; }
if [ -n "$3" ]; then . $3; else sleep ${2:-30}; import -window root $S/a.png; fi
[ -n "$V" ] && { kill -INT $V; wait $V; }
kill $F $X 2>/dev/null; ls $S/*.png

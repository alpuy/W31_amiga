#!/bin/bash
# the libraries' resources, the fonts and the settings into hd/WINDOWS
cd "$(dirname "$0")/.."; . tools/env.sh
S=hd/WINDOWS/SYSTEM; mkdir -p $S hd/TEMP
for p in USER:USER.EXE GDI:GDI.EXE DISPLAY:VGA.DRV SHELL:SHELL.DLL COMMDLG:COMMDLG.DLL; do
  python3 -I tools/mkres.py $W16/build/dos/${p#*:} $S/${p%%:*}.RES || echo no $p; done
for f in $W16/build/fonts/*.FON; do python3 -I tools/mkres.py $f $S/$(basename $f); done
L=$(mktemp -d); python3 tools/lowfont.py $L $W16 >/dev/null; mkdir -p $S/LOW                  # half-height fonts, for 240p
for f in $L/*.FON; do python3 -I tools/mkres.py $f $S/LOW/$(basename $f); done; rm -r $L
# TrueType: the Liberation fonts as they are (SIL Open Font License) and their .FOT files
F=$W16/assets/fonts/liberation
for p in SANS:Sans-Regular SANSB:Sans-Bold SANSI:Sans-Italic SANSZ:Sans-BoldItalic SERF:Serif-Regular SERFB:Serif-Bold SERFI:Serif-Italic SERFZ:Serif-BoldItalic MONO:Mono-Regular MONOB:Mono-Bold MONOI:Mono-Italic MONOZ:Mono-BoldItalic; do
  n=LIB${p%%:*}; cp $F/Liberation${p#*:}.ttf $S/$n.TTF; python3 $W16/tools/mkfot.py --path $n.TTF $S/$n.TTF $S/$n.FOT; done
sed 's/\r*$/\r/' $F/OFL.TXT > $S/OFL.TXT
python3 -I tools/mkres.py $W16/build/dos/CARDS.DLL hd/WINDOWS/CARDS.DLL
python3 -I tools/mkres.py $W16/build/dos/MAIN.CPL $S/MAIN.CPL $W16/build/dos/SND.CPL
python3 tools/mkwav.py hd/WINDOWS
python3 tools/mkinfo.py hd/WINDOWS/TRASHCAN.INF trashcan
for k in drawer tool project floppy disk screen; do python3 tools/mkico.py hd/WINDOWS/${k^^}.ICO $k; done
cp $W16/assets/CONTROL.INI hd/WINDOWS/
printf '\r\n[patterns]\r\n(None)=(None)\r\nDots=136 0 34 0 136 0 34 0\r\nGrey=85 170 85 170 85 170 85 170\r\nThatch=248 116 34 71 143 23 34 113\r\nDiagonal=17 34 68 136 17 34 68 136\r\nSquares=255 129 129 129 129 129 129 255\r\nWaves=0 97 146 12 0 97 146 12\r\nBricks=255 128 128 128 255 8 8 8\r\n' >> hd/WINDOWS/CONTROL.INI
python3 tools/mkpaper.py hd/WINDOWS
python3 tools/mkpdffont.py hd/WINDOWS/PDFVIEW.FNT
mkdir -p build/ne; python3 tools/mkne.py build/ne/PDFVIEW.EXE pdf
for g in MAIN ACCESSOR GAMES; do python3 $W16/tools/mkgrp.py -d $W16/build/dos -d build/ne progman/$g.txt hd/WINDOWS/$g.GRP; done
printf '[Settings]\r\nWindow=40 8 600 400 1\r\ndisplay.drv=vga.drv\r\nOrder= 2 3 1\r\n\r\n[Groups]\r\nGroup1=C:\\WINDOWS\\MAIN.GRP\r\nGroup2=C:\\WINDOWS\\ACCESSOR.GRP\r\nGroup3=C:\\WINDOWS\\GAMES.GRP\r\n' > hd/WINDOWS/PROGMAN.INI

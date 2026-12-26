#!/bin/bash
# the libraries' resources, the fonts and the settings into hd/WINDOWS
cd "$(dirname "$0")/.."; . tools/env.sh
S=hd/WINDOWS/SYSTEM; mkdir -p $S hd/TEMP
for p in USER:USER.EXE GDI:GDI.EXE DISPLAY:VGA.DRV SHELL:SHELL.DLL COMMDLG:COMMDLG.DLL; do
  python3 -I tools/mkres.py $W16/build/dos/${p#*:} $S/${p%%:*}.RES || echo no $p; done
for f in $W16/build/fonts/*.FON; do python3 -I tools/mkres.py $f $S/$(basename $f); done

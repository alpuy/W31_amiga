#!/bin/bash
# pack.sh - out/Windows31 (the drawer to copy to the Amiga's hard disk) and its archives
cd "$(dirname "$0")/.."; . tools/env.sh; R=out/pkg; rm -rf $R; mkdir -p $R/Windows31
cp -r hd/. $R/Windows31/; cp out/Win $R/Windows31/; rm -f $R/Windows31/DEBUG
mkdir -p $R/Windows31/TEMP; echo > $R/Windows31/TEMP/README.TXT
python3 tools/mkinfo.py $R/Windows31/Win.info tool; python3 tools/mkinfo.py $R/Windows31.info drawer
python3 tools/mkinfo.py $R/Windows31/Arranque.info tool; cp LEEME.txt $R/Windows31/LEEME.TXT; cp LEEME.txt $R/
mkdir $R/Windows31/LICENSES; cp $W16/LICENSE $R/Windows31/LICENSES/W16.TXT; cp $W16/shell/calc/LICENSE-mscalc.txt $R/Windows31/LICENSES/MSCALC.TXT; cp LICENSES/PDFVIEW.TXT $R/Windows31/LICENSES/; cp hd/WINDOWS/SYSTEM/OFL.TXT $R/Windows31/LICENSES/LIBERATN.TXT
cd $R; rm -f ../Windows31-Amiga.*; zip -qr ../Windows31-Amiga.zip *
rm -f ../Windows31-Amiga.lha; lha aq ../Windows31-Amiga.lha * >/dev/null 2>&1
ls -l ../Windows31-Amiga.*

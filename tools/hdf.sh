#!/bin/bash
# hdf.sh [MB] - out/Windows31-boot.hdf: a hard disk (RDB, one FFS partition) that starts in Windows.
# Needs amitools (pip install amitools). GAMES=dir puts more files on it.
cd "$(dirname "$0")/.."; . tools/env.sh; M=${1:-60}; O=${OUT:-out/Windows31-boot.hdf}; D=$(mktemp -d); rm -f $O
mkdir -p $D/S $D/C $D/L $D/Libs $D/Devs $D/Fonts $D/T $D/Prefs/Env-Archive $D/Utilities $D/Games
cp -r out/pkg/Windows31 out/pkg/Windows31.info $D/; cp build/wb/LoadWB $D/C/; cp LEEME.txt $D/; [ -n "$GAMES" ] && cp -r $GAMES/. $D/
cat > $D/S/Startup-Sequence <<X
; Windows en lugar del Workbench. Al salir de Windows sigue por aqui.
FailAt 21
If EXISTS C:SetPatch
  C:SetPatch QUIET
EndIf
If EXISTS C:Assign
  C:Assign >NIL: ENV: RAM:
EndIf
Path >NIL: SYS:C SYS:Utilities ADD
CD SYS:Windows31
Win
CD SYS:
C:LoadWB
X
# (max_transfer: with more, some CF cards lose data on the A1200's IDE)
rdbtool $O create size=${M}Mi + init + add size=100% name=DH0 dostype=DOS3 bootable=True max_transfer=0x1fe00 > /dev/null || exit 1
xdftool $O open part=DH0 + format Windows ffs+intl > /dev/null || exit 1
{ echo "$O open part=DH0"; } > /dev/null
a=(xdftool $O open part=DH0); for f in $D/*; do a+=(+ write "$f"); done; "${a[@]}" || exit 1
rm -rf $D; ls -l $O

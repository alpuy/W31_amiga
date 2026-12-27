#!/bin/sh
# the programs' help: help/NAME.txt -> hd/WINDOWS/NAME.HLP (OpenWatcom's whc)
cd "$(dirname "$0")/.." || exit 1
for f in help/*.txt; do
    n=$(basename "$f" .txt)
    python3 tools/mkhelp.py "$f" "hd/WINDOWS/$n.HLP" || echo "FAIL $n"
done

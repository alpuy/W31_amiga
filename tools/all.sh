#!/bin/bash
# all.sh - every program (after tools/build.sh, whenever the API table changed)
cd "$(dirname "$0")/.."
echo progman notepad calc clock reversi klondike charmap taskman winver sysedit winfile pbrush cardfile calendar write control soundrec winhelp | tr ' ' '\n' | xargs -P5 -I{} tools/app.sh {} | grep -v bytes
tools/savers.sh | grep -v bytes

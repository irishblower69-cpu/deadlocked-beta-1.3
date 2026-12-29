#!/bin/bash
# Test run with no window. usage: play.sh NAME FRAMES [game arguments]; a picture every EVERY frames in shots/NAME
R="$(cd "$(dirname "$0")" && pwd)"; W="$(cygpath -m "$R")"; N=$1; F=$2; shift 2; mkdir -p "$R/shots/$N" "$R/runs/cards-$N"; rm -f "$R/shots/$N"/*.png
export OPENRAC_HIDDEN=1 OPENRAC_SHOT="${EVERY:-200}:$W/shots/$N/f"
cd "$R/DeadRAC-merged/port/build/release" || exit 1
timeout ${LIMIT:-240} ./deadrac-rac4-ntsc.exe --data "$W/data" --levels "$W/DeadRAC-merged/assets/port/rac4/ntsc" --cards "$W/runs/cards-$N" --window --skip-movies --frames $F "$@" > "$R/runs/$N.log" 2>&1
echo "exit $?"; grep -E "\[(error|warning)\]|Reason|^[0-9]+ .*func_" "$R/runs/$N.log" | sort | uniq -c | sort -rn | head -25 | cut -c1-200; ls "$R/shots/$N" | sort -V | tail -n 3

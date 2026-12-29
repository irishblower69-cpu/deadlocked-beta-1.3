#!/bin/bash
# Prepares the lighting (bounced light, reflections) of the levels: bash bake.sh [level numbers; all without].
# Goes to data/probes/rac4-ntsc, where the game finds it. Levels that are up to date are skipped. log: logs/bake-*.log
H="$(cd "$(dirname "$0")" && pwd -W)"; L="$H/DeadRAC-merged/assets/port/rac4/ntsc"; O="${OUT:-$H/data/probes/rac4-ntsc}"
cd "$H/DeadRAC-merged" || exit 1; mkdir -p "$O"
# The processor traces the light; the graphics card path does not work yet.
# A new export has no gameplay file; the baker wants an empty one.
for d in "$L"/level_*; do mkdir -p "$d/bake-inputs"; [ -f "$d/bake-inputs/gameplay.bin" ] || head -c 160 /dev/zero > "$d/bake-inputs/gameplay.bin"; done
D="${LEVELS:-$L}"
nice -n 5 port/build/release/deadrac-enhanced-baker.exe --bake-all --profiles-dir "$H/DeadRAC-merged/port/enhanced/lighting/profiles" --levels-dir "$D" --output-dir "$O" --jobs ${J:-2} --threads ${T:-14} --update > "$H/logs/bake.log" 2>&1; r=$?
grep -E "^\[|error|: failed" "$H/logs/bake.log" | cut -c1-240 | tail -60; echo "bake exit $r"; exit $r

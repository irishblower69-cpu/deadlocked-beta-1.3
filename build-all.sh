#!/bin/bash
# The game, the mods and the lighting in one go ("Build everything.cmd" runs this). Only what changed is made again.
# A code mod or lighting that fails does not take the built game away. log: logs/build-all.log, and each step's own log beside it.
H="$(cd "$(dirname "$0")" && pwd)"; cd "$H" || exit 1; mkdir -p logs; A="$H/logs/build-all.log"; : > "$A"
B="$H/OpenRAC-merged/port/build/release"; LV="$H/OpenRAC-merged/assets/port/rac4/ntsc"
say() { echo "$@" | tee -a "$A"; }
clock() { printf '%d:%02d' $(($1/60)) $(($1%60)); }
if tasklist 2>/dev/null | grep -qiE "^openrac-(rac4|enhanced)"; then
  say "The game (or its lighting tool) is running. Close it, then run this again. Nothing was changed."; exit 2; fi

# run NAME LOG PATTERN COMMAND...: runs a step; shows the time and the newest progress mark in its log.
bash disc-check.sh | tee -a "$A"; [ ${PIPESTATUS[0]} = 0 ] || exit 3

run() {
  local name="$1" log="$2" pattern="$3" next=15 s=$SECONDS out="$H/logs/build-all-step.txt" p r; shift 3
  say "== $name"; touch "$H/logs/.step"; "$@" > "$out" 2>&1 & p=$!
  while kill -0 $p 2>/dev/null; do sleep 1
    if (( SECONDS-s >= next )); then next=$((next+15))
      local at=""; [ "$log" -nt "$H/logs/.step" ] && at="$(tail -c 4000 "$log" 2>/dev/null | tr '\r' '\n' | grep -oE "$pattern" | tail -1)"
      echo "   $(clock $((SECONDS-s)))  $at"; fi; done
  wait $p; r=$?; grep -v '^$' "$out" | tail -40 | cut -c1-240 | sed 's/^/   /' | tee -a "$A"
  say "   $([ $r = 0 ] && echo finished || echo FAILED) in $(clock $((SECONDS-s)))"; rm -f "$out" "$H/logs/.step"; return $r; }

T0=$SECONDS; bad=()
NO_PAUSE=1 cmd //c '.\back-up-saves.cmd' > /dev/null 2>&1 < /dev/null
L="$H/logs/build-quick.log"; [ -f "$B/.ninja_log" ] || { L="$H/logs/build-ours.log"; say "The first build takes about half an hour."; }
run "1 of 3: the game" "$L" '^\[[0-9]+/[0-9]+\]' bash build-quick.sh || {
  say ""; say "The game was not built: the lines above say why. The mods and the lighting were not touched."; exit 1; }

mods() { local r=0; export NO_PAUSE=1; cmd //c '.\Build code mods.cmd' < /dev/null || r=1; cmd //c '.\Add a mod.cmd' < /dev/null || r=1; return $r; }
run "2 of 3: the mods" /dev/null x mods || bad+=("the mods")

lighting() {
  bash build-baker.sh || return 1
  local n t=${T:-$(( $(nproc) > 3 ? $(nproc) - 2 : 1 ))}; export T=$t J=${J:-$(( t >= 12 ? 6 : t >= 4 ? t / 2 : 1 ))}
  bash bake.sh > "$H/logs/build-all-bake.txt"; local r=$?
  [ $r = 0 ] || grep -vE ": (baked|up to date)" "$H/logs/build-all-bake.txt"
  n=$(grep -cE "^\[[0-9]+/[0-9]+\].*: baked" "$H/logs/bake.log")
  echo "$n levels made, $(grep -cE "^\[[0-9]+/[0-9]+\].*: up to date" "$H/logs/bake.log") already up to date"; rm -f "$H/logs/build-all-bake.txt"; return $r; }
run "3 of 3: the lighting (about 10 minutes when every level is new)" "$H/logs/bake.log" '^\[[0-9]+/[0-9]+\]' lighting || bad+=("the lighting")

say ""
if [ ${#bad[@]} = 0 ]; then say "Done in $(clock $((SECONDS-T0))): the game, the mods and the lighting are ready. Start it with the Deadlocked shortcut or Play Deadlocked.cmd."; exit 0; fi
say "The game is built and can be played, but this did not work: ${bad[*]}. The lines above say why. Took $(clock $((SECONDS-T0)))."; exit 1

#!/bin/bash
# Runs levels hidden, with what each asked to draw and did not. usage: sweep.sh NAME FRAMES LEVEL...
cd "$(dirname "$0")"; N=$1; F=$2; shift 2; mkdir -p "runs/$N"; W="$(cygpath -m "$PWD")"
export OPENRAC_DIRECT=1 OPENRAC_UNCAPPED=1 OPENRAC_AUDIO_TICKED=1 OPENRAC_INVINCIBLE=1 OPENRAC_SKIP_SCENES=${SKIP:-1} OPENRAC_PRESS=${PRESS:-300:4000:10}
printf '%s\n' "$@" | xargs -P ${JOBS:-3} -I{} bash -c 'OPENRAC_DRAW_COVERAGE="'"$W/runs/$N"'/cov{}.json" OPENRAC_STATE_DUMP="'"$W/runs/$N"'/state{}.json" ./play-merged.sh '"$N"'-{} '"$F"' --level {} > runs/'"$N"'/out{}.txt 2>&1'
for l in "$@"; do echo "== level $l: $(head -n 1 runs/$N/out$l.txt) $(grep -E "frames, |control at" runs/$N-$l.log | tr '\n' ' ')"; grep -vE "two functions at|the copy at" "runs/$N-$l.log" | grep -E "\[(error|warning)\]" | sort | uniq -c | sort -rn | head -6 | cut -c1-230; done

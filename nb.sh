#!/bin/bash
# Continues the merged build past errors, to list them all. usage: nb.sh [ninja targets]
cd "$(dirname "$0")/DeadRAC-merged/port/build/release" || exit 1
N=ninja; for v in "/c/Program Files/Microsoft Visual Studio"/*/* "/c/Program Files (x86)/Microsoft Visual Studio"/*/*; do
  c="$v/Common7/IDE/CommonExtensions/Microsoft/CMake/Ninja/ninja.exe"; [ -x "$c" ] && { N="$c"; break; }; done
export PATH="/c/Program Files/LLVM/bin:$PATH" OPENRAC_CI_DEPENDENCY_SOURCES=1 PYTHONIOENCODING=utf8; s=$SECONDS
"$N" -k 0 -j ${J:-$(nproc)} "$@" > ../../../../logs/nb.log 2>&1; r=$?; echo "exit $r in $((SECONDS-s)) s"
grep -E "FAILED:" ../../../../logs/nb.log | cut -c1-160 | head -40; grep -E "error:|Error:|undefined symbol|ERROR" ../../../../logs/nb.log | sed 's#.*DeadRAC-merged/##' | sort -u | cut -c1-230 | head -${MAX:-90}

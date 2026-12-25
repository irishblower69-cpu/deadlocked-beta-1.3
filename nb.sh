#!/bin/bash
# Continues the merged build past errors, to list them all. usage: nb.sh [ninja targets]
cd "$(dirname "$0")/OpenRAC-merged/port/build/release" || exit 1
N="/c/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/Ninja/ninja.exe"
export PATH="/c/Program Files/LLVM/bin:$PATH" OPENRAC_CI_DEPENDENCY_SOURCES=1 PYTHONIOENCODING=utf8; s=$SECONDS
"$N" -k 0 -j ${J:-13} "$@" > ../../../../logs/nb.log 2>&1; r=$?; echo "exit $r in $((SECONDS-s)) s"
grep -E "FAILED:" ../../../../logs/nb.log | cut -c1-160 | head -40; grep -E "error:|Error:|undefined symbol|ERROR" ../../../../logs/nb.log | sed 's#.*OpenRAC-merged/##' | sort -u | cut -c1-230 | head -${MAX:-90}

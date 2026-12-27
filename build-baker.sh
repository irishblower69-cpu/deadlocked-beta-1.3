#!/bin/bash
# Builds the lighting baker (openrac-enhanced-baker) and its Embree library, then the game. log: logs/build-baker.log
H="$(cd "$(dirname "$0")" && pwd)"; O="$H/OpenRAC-merged"; B="$O/port/build/release"; L="$H/logs/build-baker.log"
export PYTHONIOENCODING=utf8 OPENRAC_CI_DEPENDENCY_SOURCES=1
command -v clang > /dev/null || export PATH="/c/Program Files/LLVM/bin:$PATH"
for v in "/c/Program Files/Microsoft Visual Studio"/*/* "/c/Program Files (x86)/Microsoft Visual Studio"/*/*; do
  c="$v/Common7/IDE/CommonExtensions/Microsoft/CMake"; [ -x "$c/CMake/bin/cmake.exe" ] && { export PATH="$c/CMake/bin:$c/Ninja:$PATH"; break; }; done
s=$SECONDS; cd "$O" || exit 1
D=$(python - 2> "$L" <<'P'
import sys, os, contextlib; sys.path.insert(0,'tools')
import build_port as b
b.build_jobs=lambda: 14
cache=b.read_cache(b.PORT/'build'/'release')
with contextlib.redirect_stdout(sys.stderr): d=b.build_embree('cmake', dict(os.environ), None, {k:v for k,v in cache.items() if k in ('CMAKE_C_COMPILER','CMAKE_CXX_COMPILER','CMAKE_MAKE_PROGRAM')})
print(d.as_posix())
P
) && D="$(printf "%s" "$D" | tr -d "\r" | tail -n 1)" || { echo "Embree: failed"; tail -20 "$L"; exit 1; }
echo "Embree ready in $((SECONDS-s)) s: $D"
cd "$B" && cmake -DOPENRAC_PROBE_BAKER=ON -Dembree_DIR="$D" . >> "$L" 2>&1 && cmake --build . --parallel 14 --target openrac-enhanced-baker openrac-rac4-ntsc >> "$L" 2>&1; r=$?
echo "baker and game: exit $r in $((SECONDS-s)) s"; [ $r = 0 ] || grep -E "error|undefined symbol|FAILED" "$L" | head -20 | cut -c1-260; exit $r

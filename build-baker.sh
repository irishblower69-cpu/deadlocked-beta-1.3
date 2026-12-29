#!/bin/bash
# Builds the lighting baker (deadrac-enhanced-baker) and its Embree library, then the game. log: logs/build-baker.log
H="$(cd "$(dirname "$0")" && pwd)"; O="$H/DeadRAC-merged"; B="$O/port/build/release"; L="$H/logs/build-baker.log"
export PYTHONIOENCODING=utf8 OPENRAC_CI_DEPENDENCY_SOURCES=1
# Once more, in Visual Studio's build environment.
[ -n "$IN_BUILD_ENV" ] || exec python "$H/in-build-env.py" "$(cygpath -w "$BASH")" "$H/build-baker.sh"
command -v clang > /dev/null || export PATH="/c/Program Files/LLVM/bin:$PATH"
for v in "/c/Program Files/Microsoft Visual Studio"/*/* "/c/Program Files (x86)/Microsoft Visual Studio"/*/*; do
  c="$v/Common7/IDE/CommonExtensions/Microsoft/CMake"; [ -x "$c/CMake/bin/cmake.exe" ] && { export PATH="$c/CMake/bin:$c/Ninja:$PATH"; break; }; done
# Two of the processor's threads are left free, and each job gets a gigabyte of memory.
n=$(nproc); m=$(awk '/MemTotal/{print int($2/1048576)}' /proc/meminfo); j=$(( n > 4 ? n - 2 : n )); [ "${m:-0}" -gt 0 ] && [ $j -gt $m ] && j=$m; export JOBS=${JOBS:-$j}
s=$SECONDS; cd "$O" || exit 1
D=$(python - 2> "$L" <<'P'
import sys, os, contextlib; sys.path.insert(0,'tools')
import build_port as b
b.build_jobs=lambda: int(os.environ['JOBS'])
cache=b.read_cache(b.PORT/'build'/'release')
with contextlib.redirect_stdout(sys.stderr): d=b.build_embree('cmake', dict(os.environ), None, {k:v for k,v in cache.items() if k in ('CMAKE_C_COMPILER','CMAKE_CXX_COMPILER','CMAKE_MAKE_PROGRAM')})
print(d.as_posix())
P
) && D="$(printf "%s" "$D" | tr -d "\r" | tail -n 1)" || { echo "Embree: failed"; tail -20 "$L"; exit 1; }
echo "Embree ready in $((SECONDS-s)) s: $D"
cd "$B" || exit 1
# Setting the build up again converts the whole game again (3.5 minutes): only when it is not set up for the baker yet.
grep -q '^OPENRAC_PROBE_BAKER:[A-Z]*=ON' CMakeCache.txt && grep -qiF "=$D" CMakeCache.txt || cmake -DOPENRAC_PROBE_BAKER=ON -Dembree_DIR="$D" . >> "$L" 2>&1 || { echo "setting up the build failed"; tail -8 "$L" | cut -c1-240; exit 1; }
cmake --build . --parallel $JOBS --target deadrac-enhanced-baker deadrac-rac4-ntsc >> "$L" 2>&1; r=$?
echo "baker and game: exit $r in $((SECONDS-s)) s"; [ $r = 0 ] || grep -E "error|undefined symbol|FAILED" "$L" | head -20 | cut -c1-260; exit $r

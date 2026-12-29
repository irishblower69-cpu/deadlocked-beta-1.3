#!/bin/bash
# Build again after changing only the engine (port/**.cpp, .h): skips build-ours.sh's set-up step, which takes about 3.5 minutes.
# Ninja still checks every file, and converts and configures again by itself when their inputs changed.
# If it fails for any reason but an error in the code, build-ours.sh runs instead. log: logs/build-quick.log
H="$(cd "$(dirname "$0")" && pwd)"; L="$H/logs/build-quick.log"; B="$H/DeadRAC-merged/port/build/release"
bash "$H/disc-check.sh" || exit 3
[ -f "$B/.ninja_log" ] || exec bash "$H/build-ours.sh"
export PYTHONIOENCODING=utf8 OPENRAC_CI_DEPENDENCY_SOURCES=1
# The compiler must be found by name: the converter runs "clang".
command -v clang > /dev/null || export PATH="/c/Program Files/LLVM/bin:$PATH"
for v in "/c/Program Files/Microsoft Visual Studio"/*/* "/c/Program Files (x86)/Microsoft Visual Studio"/*/*; do
  c="$v/Common7/IDE/CommonExtensions/Microsoft/CMake"; [ -x "$c/CMake/bin/cmake.exe" ] && { export PATH="$c/CMake/bin:$c/Ninja:$PATH"; break; }; done
# Two of the processor's threads are left free, and each job gets a gigabyte of memory.
n=$(nproc); m=$(awk '/MemTotal/{print int($2/1048576)}' /proc/meminfo); j=$(( n > 4 ? n - 2 : n )); [ "${m:-0}" -gt 0 ] && [ $j -gt $m ] && j=$m
s=$SECONDS; cd "$B" && python "$H/in-build-env.py" cmake --build . --parallel ${JOBS:-$j} --target deadrac-rac4-ntsc > "$L" 2>&1; r=$?; echo "quick build: exit $r in $((SECONDS-s)) s"
[ $r = 0 ] && exit 0
if ! grep -q "file not found" "$L" && grep -qE "^[^ ].*\.(c|cpp|h|inc):[0-9]+:[0-9]+: (fatal )?error:|undefined symbol" "$L"; then
  grep -E "error:|undefined symbol" "$L" | head -20 | cut -c1-240; exit $r  # the code is wrong: the other script would stop there too
fi
tail -n 4 "$L" | cut -c1-240; echo "falling back to build-ours.sh"; exec bash "$H/build-ours.sh"

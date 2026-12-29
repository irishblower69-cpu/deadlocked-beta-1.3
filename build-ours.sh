#!/bin/bash
# Build the port (after prepare.sh). log: logs/${LOG:-build.log}
bash "$(dirname "$0")/disc-check.sh" || exit 3
export DIR=DeadRAC-merged LOG=build-ours.log OPENRAC_CI_DEPENDENCY_SOURCES=1
cd "$(dirname "$0")/${DIR:-OpenRAC}" || exit 1; PY=${PY:-python}; export PYTHONIOENCODING=utf8
for v in "/c/Program Files/Microsoft Visual Studio"/*/* "/c/Program Files (x86)/Microsoft Visual Studio"/*/*; do
  c="$v/Common7/IDE/CommonExtensions/Microsoft/CMake"; [ -x "$c/CMake/bin/cmake.exe" ] && { export PATH="$c/CMake/bin:$c/Ninja:$PATH"; break; }; done
s=$SECONDS; $PY tools/build_port.py rac4-ntsc --source ../decomp-ours --no-install-deps > ../logs/${LOG:-build.log} 2>&1; r=$?; echo "build: exit $r in $((SECONDS-s)) s"
[ $r = 0 ] || { grep -nE "error|Error|undefined|Traceback" ../logs/${LOG:-build.log} | head -20 | cut -c1-240; tail -n 5 ../logs/${LOG:-build.log} | cut -c1-240; }; exit $r

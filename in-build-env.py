#!/usr/bin/env python3
"""in-build-env.py PROGRAM [ARGUMENTS] : runs a program in Visual Studio's build environment, as the first build does
(DeadRAC-merged/tools/build_port.py). Without it Clang has to find Visual Studio by itself, and on some PCs it cannot:
"fatal error: 'math.h' file not found". Its exit code is the program's, or 9 when the build tools are not there."""
import contextlib
import io
import os
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE / "DeadRAC-merged" / "tools"))
sys.dont_write_bytecode = True
import build_port  # noqa: E402

said = io.StringIO()
try:
    with contextlib.redirect_stdout(said):
        env, cmake, _ = build_port.prepare_tools(build_port.read_cache(build_port.PORT / "build" / "release"))
except build_port.BuildError as error:
    print(f"{said.getvalue()}The build tools are not ready.\n{error}", file=sys.stderr)
    sys.exit(9)
# What this run was given goes on (settings such as PYTHONIOENCODING); the environment's own names win.
env = {**{k.upper(): v for k, v in os.environ.items()}, **env, "IN_BUILD_ENV": "1"}
env["PATH"] = os.pathsep.join((str(Path(env["OPENRAC_CLANG"]).parent), str(cmake.parent), env["PATH"]))
program, *rest = sys.argv[1:]
if program == "cmake":
    program = str(cmake)
else:
    program = shutil.which(program, path=env["PATH"]) or program
if program.lower().endswith((".cmd", ".bat")):
    sys.exit(subprocess.run(f'cmd /d /s /c ""{program}""', env=env).returncode)
sys.exit(subprocess.run([program, *rest], env=env).returncode)

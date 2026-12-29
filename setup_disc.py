#!/usr/bin/env python3
"""Prepare your own Ratchet: Deadlocked disc image (NTSC-U, SCUS-97465) for building and playing.

    python setup_disc.py "path/to/your disc.iso"

Your image is only read. Needs Python 3.11 or newer. It writes, beside this file:
  data/                                    the disc's files, for playing
  DeadRAC-merged/assets/port/rac4/ntsc/    the levels, for playing
  decomp-ours/baserom/                     the game's programs, for building
These hold game data: never share or upload them (.gitignore leaves them out).
"""
import json
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ENGINE = HERE / "DeadRAC-merged"
DECOMP = HERE / "decomp-ours"


def run(*args, cwd=HERE):
    subprocess.run([sys.executable, "-B", "-X", "utf8", *map(str, args)], cwd=cwd, check=True)


def main():
    if sys.version_info < (3, 11):
        sys.exit("Python 3.11 or newer is needed: https://www.python.org/downloads/")
    if len(sys.argv) != 2 or not Path(sys.argv[1]).is_file():
        sys.exit(__doc__)
    image = Path(sys.argv[1]).resolve()
    base = DECOMP / "baserom"
    base.mkdir(exist_ok=True)

    print("Step 1 of 3: the disc's files", flush=True)
    data = HERE / "data"
    data.mkdir(exist_ok=True)
    run(ENGINE / "tools/extractor.py", image, "--game", "rac4", "--extract", "--validate", "--proj-path", data, cwd=ENGINE)

    print("\nStep 2 of 3: the game's programs", flush=True)
    # The disc's boot program is a loader that carries the game packed: the build reads the unpacked one, and so does the game.
    program = data / "iso_data/rac4/SCUS_974.65"
    if program.stat().st_size < 2_500_000:  # still the packed one
        shutil.copyfile(program, base / "SCUS_974.65")
        run(DECOMP / "tools/unpack_wad.py", cwd=DECOMP)
        run(DECOMP / "tools/split_image.py", cwd=DECOMP)
        shutil.copyfile(program, program.with_name("SCUS_974.65.raw"))
        shutil.copyfile(base / "SCUS_974.65.elf", program)
        sectors = program.with_name("sectors.tsv")
        rows = sectors.read_bytes()
        if rows.count(b"SCUS_974.65") != 1:
            sys.exit("sectors.tsv does not name the program once: is this the North American disc?")
        sectors.write_bytes(rows.replace(b"SCUS_974.65", b"SCUS_974.65.raw"))
    shutil.copyfile(program, base / "SCUS_974.65.elf")
    levels = json.loads((ENGINE / "port/game/rac4-ntsc/hostgen.json").read_text("utf8"))["asm"]["retail"]["make_dump"]["levels"]
    run(ENGINE / "port/tools/hostgen/levels_dump.py", DECOMP, "--iso", image, *(a for n in levels for a in ("--level", n)))
    made = [n for n in levels if (base / f"levels_dump/level_{n:02d}/manifest.json").is_file()]
    if made != levels:
        sys.exit(f"Level programs are missing: {sorted(set(levels) - set(made))}")

    print("\nStep 3 of 3: the levels (this takes several minutes)", flush=True)
    run(ENGINE / "extractor/extract.py", "port", image, ENGINE / "assets/port/rac4/ntsc", "--replace", cwd=ENGINE)
    print('\nDone. Next: run "Build.cmd".')


if __name__ == "__main__":
    try:
        main()
    except subprocess.CalledProcessError as e:
        sys.exit(f"\nThe disc was not set up ({Path(e.cmd[4]).name} failed; its message is above).")

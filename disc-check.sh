#!/bin/bash
# Are the files that "Set up my disc.cmd" makes all there? Without the game's programs the converter guesses what many functions
# take and hand back, and the build stops near its end ("operand of type 'void'", "too few arguments to function call").
H="$(cd "$(dirname "$0")" && pwd)"; B="$H/decomp-ours/baserom"; miss=()
[ -s "$B/SCUS_974.65.elf" ] || miss+=("the game's main program")
lv=(); for n in 00 01 02 04 05 06 07 08 10 11 13 14 15 41; do [ -s "$B/levels_dump/level_$n/manifest.json" ] || lv+=("$n"); done
[ ${#lv[@]} = 0 ] || miss+=("the programs of levels ${lv[*]}")
[ ${#miss[@]} = 0 ] && exit 0
echo "The files from your disc are not complete. Missing: $(IFS=';'; echo "${miss[*]}" | sed 's/;/, /g')."
echo "Drop your own disc image (.iso) on \"Set up my disc.cmd\", wait for \"Done\", then run this again. Nothing was built."
exit 3

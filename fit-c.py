"""Make our C readable for hostgen, and leave to the disc's instructions what would not keep its meaning. After a build that wrote
gen/report.json: adds the files to hostgen.json's skip. usage: fit-c.py header|skip"""
import json, re, sys
from pathlib import Path
R = Path(__file__).resolve().parent; SRC = R/'decomp-ours'; G = R/'DeadRAC-merged/port/game/rac4-ntsc/hostgen.json'
GEN = R/'DeadRAC-merged/port/build/release/games/rac4-ntsc/gen'
if sys.argv[1] == 'header':
    p = SRC/'include/vu0.h'; t = p.read_text('utf8')
    # Clang has no "h" (HI) register class: "l" (LO) says the same here, a place for the state of ACC or Q
    n = len(re.findall(r'"([=+&]*)h"', t)); t = re.sub(r'"([=+&]*)h"', r'"\1l"', t)
    a = '''__asm__("qmtc2.ni %0, $vf15\\n\\tvcallms 0xC60\\n\\tqmfc2.i %0, $vf15"
            : "=r"(pair) : "0"(angle) : "vf15");'''
    b = '''__asm__("qmtc2.ni %1, $vf15\\n\\tvcallms 0xC60\\n\\tqmfc2.i %0, $vf15"
            : "=r"(pair) : "r"(angle) : "vf15");'''
    # A call is no place in memory, which Clang wants of a quadword operand
    c = '"+j"(axis) : "j"(vu0_clear())'; assert t.count(c) == 1
    t = t.replace('    __asm__("vsuby.w %0, %1, %2y" : ' + c, '    ones = vu0_clear();\n    __asm__("vsuby.w %0, %1, %2y" : "+j"(axis) : "j"(ones)')
    assert t.count(a) == 1; p.write_text(t.replace(a, b), 'utf8', newline='\n'); print(n, '"h" operands'); sys.exit()
r = json.loads((GEN/'report.json').read_text('utf8')); defs = json.loads((R/'logs/defs.json').read_text())
old = R/'DeadRAC-merged/games/rac4/decomp/src'; raw = G.read_text('utf8'); skip = set(json.loads(raw)['skip']); why = {}
def leave(name, reason):
    for f in defs.get(name, []):
        if f not in skip and not (R/'DeadRAC-merged/games/rac4/decomp'/f).exists(): why.setdefault(f, reason)
for n in r['arguments_filled_with_zero']: leave(n, 'passes too few arguments')
for n, cs in r['results_zeroed'].items():
    for c in cs: leave(c, 'returns nothing, a result is used')
for n, x in r['extern_result_mismatch'].items():
    if x['used_by']: leave(n, 'returns nothing, a result is used')
for n in r['stubbed']: leave(n, 'cannot be written as PC C')
for n in r['inline_assembly_skipped']: leave(n, 'assembly the PC cannot run')
for u, ps in r['problems'].items() if isinstance(r['problems'], dict) else r['problems']:
    if any(p.startswith('Clang could not') for p in ps) and '--unreadable' in sys.argv: why.setdefault(u, 'not readable')
    if u.startswith('src/loader/'): why.setdefault(u, "the disc's loader program, not the game")
for p in (SRC/'src/loader').rglob('*.c'): why.setdefault(p.relative_to(SRC).as_posix(), "the disc's loader program, not the game")
new = sorted(set(why) - skip); m = re.search(r'"skip":\s*\[\n', raw)
G.write_text(raw[:m.end()] + ''.join(f'    {json.dumps(x)},\n' for x in new) + raw[m.end():], 'utf8', newline='\n')
c = {}
for f in new: c[why[f]] = c.get(why[f], 0) + 1
print(len(new), 'files left to the disc:', c)

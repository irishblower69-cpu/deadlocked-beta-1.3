"""Writes every function declared through a function typedef (`Callback func_X;`) as a full prototype, in the copy of our C the
port is built from: hostgen reads only those. usage: plain-prototypes.py FOLDER"""
import re, sys
from pathlib import Path
R = Path(sys.argv[1]); files = [p for t in ('src', 'include') for p in (R/t).rglob('*') if p.suffix in ('.c', '.h')]
text = {p: p.read_text('utf8', errors='surrogateescape') for p in files}
TD = re.compile(r'^typedef\s+([\w \t]+?[\s*]+)(\w+)\s*\(([^()]*(?:\([^()]*\)[^()]*)*)\)\s*;', re.M)
shared, n, left = {}, 0, []
for p, t in text.items():
    if p.suffix == '.h':
        for m in TD.finditer(t): shared[m[2]] = (m[1], m[3])
for p, t in text.items():
    td = {**shared, **{m[2]: (m[1], m[3]) for m in TD.finditer(t)}}
    if not td: continue
    def full(m):
        global n
        if m[2] not in td: return m[0]
        ret, args = td[m[2]]; n += 1
        return '\n'.join(f"{m[1] or ''}{ret.rstrip()}{'' if ret.rstrip().endswith('*') else ' '}{f.strip()}({args});" for f in m[3].split(','))
    new = re.sub(r'^([ \t]*(?:extern\s+)?)(\w+)[ \t]+(\w+(?:\s*,\s*\w+)*)\s*;', full, t, flags=re.M)
    if new != t: p.write_text(new, 'utf8', errors='surrogateescape', newline='\n')
print(n, 'declarations written out;', len(shared), 'shared function typedefs')

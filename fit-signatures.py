"""Bring hostgen.json's "asm" checks in line with the last build log: drop exceptions no longer needed, add SIGS below."""
import json,re
from pathlib import Path
R=Path(__file__).resolve().parent; g=R/'DeadRAC-merged/port/game/rac4-ntsc/hostgen.json'; raw=g.read_text('utf8'); log=(R/'logs/build-ours.log').read_text('utf8',errors='replace')
SIGS=json.loads((R/'signatures-ours.json').read_text('utf8')); before=json.loads(raw)
stale=set(re.findall(r'"signature_allow" allows (func_\w+), whose',log))
i=raw.index('"signature_allow"'); head,tail=raw[:i],raw[i:]
for n in stale: tail,k=re.subn(r'\n\s*"%s": "(?:[^"\\]|\\.)*",?(?=\n)'%n,'',tail,count=1); assert k==1,n
tail=re.sub(r',(\s*\n\s*\})',r'\1',tail,count=1)
for n,why in SIGS['allow'].items():
    if n not in before['asm']['signature_allow']: tail=re.sub(r'"signature_allow": \{',lambda m:m[0]+f'\n      {json.dumps(n)}: {json.dumps(why)},',tail,count=1)
raw=head+tail; new=[n for n in SIGS['signatures'] if n not in before['asm']['signatures']]
raw=re.sub(r'"signatures": \{',lambda m:m[0]+''.join(f'\n      {json.dumps(n)}: {json.dumps(SIGS["signatures"][n])},' for n in new),raw,count=1)
d=json.loads(raw); g.write_text(raw,'utf8',newline='\n'); print('dropped',len(stale),'signatures added',len(new),'allow',len(before['asm']['signature_allow']),'->',len(d['asm']['signature_allow']))

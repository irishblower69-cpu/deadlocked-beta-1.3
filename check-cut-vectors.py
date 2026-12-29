# After a build: C files whose generated code hands a 128-bit value to (or takes one from) a call as a 32/64-bit number
import re,sys
from pathlib import Path
R=Path(__file__).resolve().parent
G=R/('DeadRAC-merged/port/build/release/games/rac4-ntsc/gen')
units=set(l.strip() for l in (G/'units.txt').read_text().splitlines())
P={}
for l in (G/'game_protos.h').read_text().splitlines():
    m=re.match(r'^([\w ]+?[ *])(\w+)\((.*)\);$',l)
    if m: P[m[2]]=(m[1].strip(),[a.strip() for a in m[3].split(',')])
def close(t,i):
    d=0
    for j in range(i,len(t)):
        if t[j]=='(':d+=1
        elif t[j]==')':
            d-=1
            if d==0:return j
def split(s):
    out=[];d=0;c=''
    for ch in s:
        if ch in '([{':d+=1
        if ch in ')]}':d-=1
        if ch==','and d==0: out.append(c);c=''
        else:c+=ch
    return out+[c]
bad={}
for sub in('overlays','game','core','net','frontbin','loader'):
    for p in (G/sub).rglob('*.c'):
        if p.relative_to(G).as_posix() not in units: continue   # left over from an earlier build
        t=p.read_text('utf8','replace')
        q={'deadrac_ti','deadrac_uti','__int128'}
        for _ in range(3):
            for m in re.finditer(r'typedef ([\w ]+?) (\w+);',t):
                if m[1].split()[-1] in q or m[1] in q: q.add(m[2])
        Q='|'.join(map(re.escape,q)); vals=set(re.findall(r'\b(?:%s) (\w+)\s*(?:=|;|,|\))'%Q,t))
        for m in re.finditer(r'\b(func_\w+)\(',t):
            f=m[1]
            if f not in P: continue
            e=close(t,m.end()-1)
            if e is None or t[e+1:e+3].strip().startswith('{') or t[max(0,m.start()-12):m.start()].rstrip().endswith(('int','void','gaddr','float','long')) : continue
            ret,ps=P[f]
            for k,a in enumerate(split(t[m.end():e])):
                if k<len(ps) and '128' not in ps[k] and 'float' not in ps[k] and re.match(r'\s*\((int|unsigned int|s32|u32|long long|unsigned long long|gaddr)\)',a):
                    core=re.sub(r'^\s*\([\w ]+\)','',a)
                    core2=re.sub(r'^[(\s]+','',core)
                    if re.match(r'(GREF\((%s),)|((%s)\))'%(Q,Q),core2) or re.fullmatch(r'[\s(]*(\w+)[\s)]*',core) and re.fullmatch(r'[\s(]*(\w+)[\s)]*',core)[1] in vals:
                        bad.setdefault(str(p.relative_to(G)),set()).add(f'{f} arg{k}')
            pre=t[max(0,m.start()-40):m.start()]
            if re.search(r'\((%s)\)\(+$'%Q,pre) and '128' not in ret: bad.setdefault(str(p.relative_to(G)),set()).add(f'{f} result ({ret})')
# The same through a call by address (a level function called from code all levels share): no prototype, the type is in the cast
addr={}
for u in sorted(units):
    p=G/u
    if not p.is_file(): continue
    for m in re.finditer(r'\((?:u128|vu0_q|deadrac_u?ti|__int128)\)\(+(?:\((?:u128|vu0_q|deadrac_u?ti|__int128)\))?\(*GFN\((\w[\w ]*?) \(\*\)\([^)]*\), *(?:deadrac_call_in_copy\([^)]*?0x([0-9A-F]+)u\))?',p.read_text('utf8','replace')):
        if '128' not in m[1]: addr.setdefault(u,set()).add(f'the function at 0x{m[2] or "?"} returns')
S=R/'decomp-ours/src'; quad={l.split('\t')[0]:l.split('\t')[1] for l in open(R/'DeadRAC-merged/port/game/rac4-ntsc/tables/quad_functions.tsv').read().splitlines() if l and l[0]!='#'}
real=[]
for k,v in sorted(bad.items()):
    k=k.replace('\\','/'); src=S/k
    if not src.is_file():
        c=list(S.rglob(Path(k).name)); src=c[0] if c else None
    t=src.read_text('utf8','replace'); why=[]
    T=set(re.findall(r'(\w+)\s+__attribute__\s*\(\(\s*(?:__)?mode(?:__)?\s*\(\s*(?:__)?TI',t))|{'vu0_q'}
    for d in re.finditer(r'^\s*(?:extern )?([\w ]+?)\s*(\**)\s*(func_\w+)\s*\(([^;{]*)\)[^;{]*;',t,re.M):
        r,st,n,a=d.groups()
        if not st and (r.split() or [''])[-1] in T: why.append(n+' returns')
        if any((x.split() or [''])[0] in T and '*' not in x for x in a.split(',')): why.append(n+' takes')
    own=[f for f in re.findall(r'^(?!extern|static)[^\n;=]*?\b(func_\w+)\([^;]*?\)\s*\{',t,re.M)]
    if why: real.append(str(src.relative_to(S.parent)).replace('\\','/')); print(real[-1],why,'OWN',[(o,quad.get(o)) for o in own])
for u,w in sorted(addr.items()): real.append('src/'+u); print(real[-1],sorted(w))
print(len(real),'files cut a 128-bit value: add them to skip in hostgen.json (and their quad_functions row if they take one themselves)' if real else 'files: OK'); sys.exit(bool(real))

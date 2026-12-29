"""Make decomp-ours: our C and headers with the function tables this engine is tuned for, and list the C files to leave to the
disc's instructions (skip-ours.txt): functions the engine has hand-checked settings for, or that the two tables cut differently.
usage: prepare-ours.py [--write]"""
import json, re, sys, shutil
from pathlib import Path
R=Path(__file__).resolve().parent; ENG=R/'DeadRAC-merged'; OLD=ENG/'games/rac4/decomp'; NEW=R/'decomp-new'; OUT=R/'decomp-ours'
def rows(p): return {l.split('\t')[0]:l.rstrip('\n').split('\t') for l in open(p,encoding='utf8') if l.strip() and not l.startswith('#')}
def places(r): return [(p.rsplit(':',1)[0], int(p.rsplit(':',1)[1],16)) for p in r[6].split(',')]
old,new=rows(OLD/'config/us/functions.tsv'),rows(NEW/'config/us/functions.tsv')
cfg=json.loads((ENG/'port/game/rac4-ntsc/hostgen.json').read_text('utf8')); base=set(cfg['skip'])
tuned=set(re.findall(r'func_\w+',json.dumps({k:v for k,v in cfg.items() if k!='skip'})))
tuned|={w for t in (ENG/'port/game/rac4-ntsc/tables').glob('*.tsv') if t.stem not in ('call_copies','data_copies') for w in re.findall(r'func_\w+',t.read_text('utf8'))}
rx=re.compile(r'^(?!static)[A-Za-z_][^;{}=()#]*?\b(func_\w+)\s*\([^;{}]*\)\s*\{',re.M)
def cdefs(root):
    return {p.relative_to(root).as_posix():set(rx.findall(p.read_text('utf8',errors='replace'))) for p in (root/'src').rglob('*.c') if p.relative_to(root/'src').parts[0] not in('pal','libgcc','libm')}
od,nd=cdefs(OLD),cdefs(NEW); had={f for p,fs in od.items() if p not in base for f in fs}
spans={}
for n,r in old.items():
    for prog,a in places(r): spans.setdefault(prog,[]).append((a,a+int(r[2]),n))
for v in spans.values(): v.sort()
import bisect
def clash(r):
    s=int(r[2])
    for prog,a in places(r):
        v=spans.get(prog,[]); i=bisect.bisect_left(v,(a+s,))
        while i and v[i-1][0]>a-70000:
            i-=1
            if v[i][1]>a and v[i][0]<a+s: return v[i][2]
skip,why,add={},{},{}
def leave(p,w): skip.setdefault(p,w); why[w]=why.get(w,0)+1
for p,fs in nd.items():
    if p in base: continue
    for f in fs:
        if f in had: continue                       # the engine already ran its C
        if f in tuned: leave(p,'tuned')
        o,n=old.get(f),new.get(f)
        if o and n and (o[2],o[3])!=(n[2],n[3]): leave(p,'cut differently')
        elif n and not o:
            if clash(n): leave(p,'cut differently')
            else: add[f]='\t'.join(n)
back=[p for p in od if p not in base and p not in nd]
print('C files',len(nd),'left out',len(skip),why,'rows added',len(add)); kept={f for p,fs in nd.items() if p not in skip and p not in base for f in fs}
print('functions as C: engine had',len(had),'now',len(kept),'; engine C lost',len(had-kept),sorted(had-kept)[:12]); print('files only the engine has',len(back))
if '--write' in sys.argv:
    if OUT.exists(): sys.exit('decomp-ours exists')
    ig=shutil.ignore_patterns('pal','__pycache__')
    shutil.copytree(NEW/'src',OUT/'src',ignore=ig); shutil.copytree(NEW/'include',OUT/'include'); shutil.copytree(OLD/'config',OUT/'config')
    for x in ('tools',): shutil.copytree(OLD/x,OUT/x,ignore=ig)
    h=OUT/'include/ui_object.h'   # hostgen does not read a function declared through a typedef
    h.write_text(re.sub(r'^UiObjectFlagCallback (func_\w+);',r's32 \1(void *object, u32 mask, u32 value);',h.read_text('utf8'),flags=re.M),'utf8',newline='\n')
    with open(OUT/'config/us/functions.tsv','a',encoding='utf8',newline='\n') as f:
        f.writelines(l+'\n' for f_,l in sorted(add.items()) if f_ in kept)
(R/'skip-ours.txt').write_text('\n'.join(sorted(skip))+'\n')

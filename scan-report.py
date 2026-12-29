"""Makes a report of the play scanner's scans (mods_src/play_scanner.c).
usage: scan-report.py [scan.txt ...] [--log FILE] [--no-open] [--new]      default: the newest scan
--new: only when the newest scan has no report yet (Play Deadlocked.cmd runs this after each game).
Writes beside the scan: NAME.html (to read) and NAME-leads.tsv (each function seen, with its evidence).
The leads are guesses from what ran together: nothing here changes a label."""
import collections, csv, ctypes as C, html, math, os, re, sys
from ctypes import wintypes as W
from pathlib import Path
HERE = Path(__file__).resolve().parent
# The list of what each function is: docs/us-functions/functions.tsv of the decompilation. scan-labels.txt beside this
# file may name another place for it. Without a list the report gives the functions' names alone.
OWN = HERE / 'scan-labels.txt'
LABELS = ([Path(OWN.read_text(encoding='utf8').strip())] if OWN.exists() else []) + [HERE / 'docs/us-functions/functions.tsv']
BUTTONS = {1: 'L2', 2: 'R2', 4: 'L1', 8: 'R1', 0x10: 'Triangle', 0x20: 'Circle', 0x40: 'Cross', 0x80: 'Square', 0x100: 'Select',
           0x200: 'L3', 0x400: 'R3', 0x800: 'Start', 0x1000: 'Up', 0x2000: 'Right', 0x4000: 'Down', 0x8000: 'Left'}
LEVELS = {-1: 'the main menu', 0: 'the online menu', 1: 'DreadZone Station', 2: 'Catacrom Four', 4: 'Sarathos', 5: 'the Dark Cathedral', 6: 'Shaar',
          7: 'the Valix Belt', 8: 'Mining Facility', 10: 'Torval', 11: 'Tempus', 13: 'Maraxus', 14: 'Ghost Station', 15: 'the Control Level', 41: 'the Battledome'}

class Symbols:
    """Names of addresses in the exe, from the .pdb the build left beside it (Windows' own DbgHelp; nothing is downloaded)."""
    class Info(C.Structure):
        _fields_ = [('SizeOfStruct', W.ULONG), ('TypeIndex', W.ULONG), ('Reserved', C.c_ulonglong * 2), ('Index', W.ULONG), ('Size', W.ULONG),
                    ('ModBase', C.c_ulonglong), ('Flags', W.ULONG), ('Value', C.c_ulonglong), ('Address', C.c_ulonglong), ('Register', W.ULONG),
                    ('Scope', W.ULONG), ('Tag', W.ULONG), ('NameLen', W.ULONG), ('MaxNameLen', W.ULONG), ('Name', C.c_char * 1024)]
    BASE = 0x140000000
    def __init__(self, exe):
        d = self.d = C.WinDLL('dbghelp'); self.h = C.c_void_p(0x5CA4)
        d.SymInitialize.argtypes = [C.c_void_p, C.c_char_p, W.BOOL]
        d.SymLoadModuleEx.argtypes = [C.c_void_p, C.c_void_p, C.c_char_p, C.c_char_p, C.c_ulonglong, W.DWORD, C.c_void_p, W.DWORD]
        d.SymLoadModuleEx.restype = C.c_ulonglong
        d.SymFromAddr.argtypes = [C.c_void_p, C.c_ulonglong, C.POINTER(C.c_ulonglong), C.POINTER(self.Info)]
        d.SymSetOptions(0x2 | 0x200)  # undecorated names; exact symbols only
        if not d.SymInitialize(self.h, str(Path(exe).parent).encode(), False) or not d.SymLoadModuleEx(self.h, None, str(exe).encode(), None, self.BASE, 0, None, 0):
            raise SystemExit(f'the names of {exe} cannot be read')
    def name(self, rva):
        i = self.Info(); i.SizeOfStruct = 88; i.MaxNameLen = 1000; off = C.c_ulonglong()
        return i.Name.decode(errors='replace') if self.d.SymFromAddr(self.h, self.BASE + rva, C.byref(off), C.byref(i)) else ''

def stamp_of(exe):
    b = Path(exe).open('rb').read(4096); at = int.from_bytes(b[0x3C:0x40], 'little'); return int.from_bytes(b[at + 8:at + 12], 'little')

def read_scan(path):
    head, windows, edges, end = {'pauses': []}, [], collections.Counter(), None
    for l in path.open(encoding='utf8', errors='replace'):
        if l.startswith('H ') and '=' in l:
            k, v = l[2:].rstrip('\n').split('=', 1); head[k] = v
        elif l.startswith('W '):
            t, *rest = l[2:].split(); w = {'t': float(t), 'f': {}}
            for r in rest:
                k, v = r.split('='); w[k] = int(v, 16) if k == 'buttons' else float(v)
            windows.append(w)
        elif l.startswith('F') and windows:
            for r in l.split()[1:]:
                a = r.split(':')
                if len(a) == 3 and a[2]: windows[-1]['f'][int(a[0], 16)] = (int(a[1]), int(a[2]))
        elif l.startswith('C'):
            for r in l.split()[1:]:
                m = re.fullmatch(r'(\w+)<(\w+):(\d+)', r)
                if m: edges[int(m[1], 16), int(m[2], 16)] += int(m[3])
        elif l.startswith('P '):  # the picture stood still: what the game's thread and the drawing one were in
            t, *rest = l[2:].split(); p = {'t': float(t)}
            for r in rest:
                k, v = r.split('='); n, *fs = v.split(','); p[k] = int(n) if not fs else (int(n), [tuple(int(x, 16 if i == 0 else 10) for i, x in enumerate(f.split(':'))) for f in fs])
            if 'ms' in p and 'level' in p: head['pauses'].append(p)
        elif l.startswith('E '): end = l[2:].strip()
    return head, windows, edges, end

def read_log(scan, given):
    """The game's log that names this scan, and its warnings and errors, each with its second in the scan (None: before it)."""
    logs = [Path(given)] if given else sorted((HERE / 'data').glob('deadrac-rac4-ntsc*.log'), key=lambda p: -p.stat().st_mtime)
    for p in logs:
        lines = p.read_text(encoding='utf8', errors='replace').splitlines()
        at = next((n for n, l in enumerate(lines) if 'scan started: ' + scan.name in l), None)
        if at is None: continue
        when = lambda l: float(m[1]) if (m := re.match(r'\+(\d+\.\d+)s ', l)) else None
        t0 = when(lines[at]); found = collections.OrderedDict()
        for n, l in enumerate(lines):
            if re.search(r'\[(warning|error|fatal)\]|\bcrash', l, re.I):
                text = re.sub(r'^\+\S+s ', '', l); t = when(l)
                e = found.setdefault(text, [0, None if t is None or t0 is None or t < t0 else t - t0, 'error' if re.search(r'\[(error|fatal)\]|crash', l, re.I) else 'warning'])
                e[0] += 1
        return p, found
    return None, {}

FAULTS = (  # the engine's own words for what the player sees go wrong: a name for each, and what tells it in the log
    ('the picture stood still', 'slow frame: '), ('a graphics setup was made while playing', 'slow setup: '),
    ('a picture was missing', 'missing picture: '), ('part of the picture was left out', 'frame recorder: '))

def picture_faults(found):
    """Freezes, missing pictures and dropped drawings of the log, each kind with its lines: (kind, seconds, times, text)."""
    return [(kind, t, n, x) for kind, mark in FAULTS for x, (n, t, _) in found.items() if mark in x and '-1 took' not in x]

def pause_cause(p, names, known, game):
    """What a pause was spent in: the deepest functions that most of its samples were in, for each thread that was busy."""
    out = []
    for who, say in (('draw', 'drawing'), ('game', 'the game')):
        n, fs = p.get(who, (0, [])) if isinstance(p.get(who), tuple) else (0, [])
        fs = sorted((f for f in fs if f[1] * 2 >= n), key=lambda f: -f[2])[:6]; told = []
        for f in fs:
            m = names.get(f[0], ''); g = game.get(f[0]); m = f'{g} ({known[g][2]})' if g in known else re.sub(r"\(.*|<.*", '', m) or f'{f[0]:x}'
            if m not in told and not re.search(r'invoke|_Call|operator|lambda', m): told.append(m)
        if told: out.append(f"{say}: {' < '.join(told[:4])}")
    return '; '.join(out)

def labels():
    for p in LABELS:
        if p.exists():
            return {r[1]: r for r in csv.reader(p.open(encoding='utf8'), delimiter='\t', quoting=csv.QUOTE_NONE) if len(r) > 5}
    return {}

def level_copies():
    """The name in the list of a level's copy of a function: (level, address) -> name (config/us/functions.tsv)."""
    out = {}
    for base in (HERE / 'decomp-ours',):
        p = base / 'config/us/functions.tsv'
        if not p.exists(): continue
        for l in p.open(encoding='utf8'):
            if l.startswith('func_'):
                for lv, at in re.findall(r'\b(\d\d):([0-9A-F]{8})\b', l): out.setdefault((lv, at), l.split('\t', 1)[0])
        break
    return out

def conditions(ws):
    """What was going on in each half second: name -> the set of windows."""
    c = collections.defaultdict(set); before = None
    for n, w in enumerate(ws):
        level = int(w['level']); c['in ' + LEVELS.get(level, f'level {level}')].add(n)
        if w['health'] > 0:
            for bit, name in BUTTONS.items():
                if w['buttons'] & bit: c[f'{name} is pressed'].add(n)
            c[f'Ratchet is in state {int(w["state"])}'].add(n)
            if w['held']: c[f'he holds item {int(w["held"])}'].add(n)
        if before is not None and before['level'] == w['level'] and before['health'] > 0:
            if w['health'] < before['health']: c['he is hurt'] |= {n, n - 1}
            if w['health'] > before['health']: c['he gains health'] |= {n, n - 1}
            if 0 < before['ammo'] - w['ammo'] < 100: c['a weapon is fired'] |= {n, n - 1}
            if w['ammo'] > before['ammo']: c['he gets ammo'] |= {n, n - 1}
        if before is not None and before['level'] != w['level']: c['a level loads'] |= {k for k in range(n - 4, n + 4) if 0 <= k < len(ws)}
        if before is not None and before['mark'] != w['mark']: c[f'mark {int(w["mark"])}'] |= {k for k in range(n - 6, n + 1) if k >= 0}
        before = w
    return c

def episodes(s): return sum(1 for n in s if n - 1 not in s and n - 2 not in s)

KEEP = 200 << 20  # bytes: the scans and their reports together
LOG_KEEP = 2 << 20

def prune(folder, keep=KEEP):
    """Deletes the oldest scans, with their reports, until all of them fit in `keep`. The newest always stays."""
    groups = collections.defaultdict(list)
    for p in folder.glob('scan-*'):
        m = re.match(r'scan-\d{4}-\d\d-\d\d_\d\d-\d\d-\d\d', p.name)
        if m and p.is_file(): groups[m[0]].append(p)
    size = {g: sum(p.stat().st_size for p in ps) for g, ps in groups.items()}; total = sum(size.values()); gone = 0
    for g in sorted(groups)[:-1]:
        if total <= keep: break
        for p in groups[g]: p.unlink()
        total -= size[g]; gone += 1
    if gone: print(f'cleared the {gone} oldest scans to stay under {keep >> 20} MB')

def keep_errors(folder, name, minutes, errors, crashes):
    """Adds this scan's errors to scans/error-log.txt, one small file for all scans; its oldest part goes when it is full."""
    p = folder / 'error-log.txt'; old = p.read_text(encoding='utf8') if p.exists() else ''
    if f'== {name}' in old: return
    text = f'== {name}, {minutes:.1f} minutes\n' + ''.join(f'  {at:>9}  x{n}  {x}\n' for _, at, n, x in errors) + ''.join(f'  crash report {c}\n' for c in crashes)
    text = old + (text if errors or crashes else text + '  nothing\n')
    if len(text) > LOG_KEEP: text = text[-LOG_KEEP:]; text = text[text.find('\n== ') + 1:]
    p.write_text(text, encoding='utf8')

def main():
    args = sys.argv[1:]; log = args.pop(args.index('--log') + 1) if '--log' in args else None
    scans = [Path(a) for a in args if not a.startswith('--')] or sorted((HERE / 'scans').glob('scan-*_??-??-??.txt'))[-1:]
    if not scans:
        if '--new' not in args: print('There is no scan yet: turn on Play scanner in the Mods tab (~) and play.')
        return
    prune(HERE / 'scans')
    for scan in scans:
        page = scan.with_suffix('.html')
        if '--new' in args and page.exists(): continue
        report(scan, page, log)
        print('report:', page)
        if '--no-open' not in args: os.startfile(page)

def report(scan, page, log):
    head, ws, edges, end = read_scan(scan); logfile, found = read_log(scan, log); exe = head.get('exe', '')
    known = labels(); names = {}; note = ''
    rvas = {r for w in ws for r in w['f']} | {r for e in edges for r in e} | {f[0] for p in head['pauses'] for k in ('game', 'draw') if isinstance(p.get(k), tuple) for f in p[k][1]}
    if not Path(exe).exists() or stamp_of(exe) != int(head['stamp'], 16):
        note = 'The game was built again after this scan, so its functions can no longer be named. Errors and slow moments below still hold.'
    else:
        s = Symbols(exe); names = {r: s.name(r) for r in rvas}
    game = {r: m[0] for r, n in names.items() if (m := re.search(r'\bfunc_(?:L\d\d_|FB_)?[0-9A-F]{8}', n))}
    copies = level_copies() if game else {}
    for r, f in game.items():
        m = re.fullmatch(r'func_L(\d\d)_([0-9A-F]{8})', f)
        if m and f not in known: game[r] = copies.get((m[1], m[2]), f)
    # The windows each function was seen in; two copies with one name are one function.
    seen = collections.defaultdict(set); total = collections.Counter(); self_ = collections.Counter(); samples = sum(w['samples'] for w in ws) or 1
    for n, w in enumerate(ws):
        for r, (a, b) in w['f'].items():
            if r in game: seen[game[r]].add(n); total[game[r]] += b; self_[game[r]] += a
    callers = collections.defaultdict(collections.Counter)
    for (c, p), k in edges.items():
        if c in game and p in game and game[c] != game[p]: callers[game[c]][game[p]] += k
    cond = conditions(ws); places = {int(w['level']) for w in ws if w['health'] > 0}
    played = {n for n, w in enumerate(ws) if w['health'] > 0}; rows = []
    for f, s in seen.items():
        best = []
        for name, c in cond.items():
            if name.startswith('in ') and len(places) < 2: continue  # one level played: it says nothing
            base = set(range(len(ws))) if name.startswith(('in ', 'a level')) else played
            inside, outside = s & c, (s & base) - c
            if len(inside) < 3 or episodes(inside) < 2 and not name.startswith(('mark', 'in ')) or not base - c: continue
            p1 = len(inside) / len(c); p2 = (len(outside) + .5) / (len(base - c) + 1); share = len(inside) / len(s)
            z = (p1 - p2) / math.sqrt(max(p2 * (1 - p2), .0025) / len(c))
            if z > 4 and p1 / p2 >= 4 and share >= .6: best.append((share, z, name, len(inside), len(s)))
        best.sort(reverse=True); r = known.get(f); how = r[4] if r else 'not in the list'
        up = [p for p, _ in callers[f].most_common(3)]
        rows.append(dict(f=f, label=(r[2] if r else ''), how=how, seen=len(s), share=total[f] / samples, self=self_[f] / samples,
                         why='; '.join(f'when {n} ({a} of the {b} half seconds it was seen)' for _, _, n, a, b in best[:3]), z=best[0][0] if best else 0,
                         up='; '.join(f'{p}: {known[p][2]}' if p in known else p for p in up)))
    unsure = lambda r: r['how'] in ('AI', 'AI, unsure', 'unknown', 'not in the list')
    with scan.with_name(scan.stem + '-leads.tsv').open('w', encoding='utf8', newline='') as o:
        t = csv.writer(o, delimiter='\t'); t.writerow(['function', 'label now', 'how it is known', 'half seconds seen', '% of the time in it or under it', 'runs', 'called by'])
        for r in sorted(rows, key=lambda r: (not unsure(r), -r['z'], -r['seen'])): t.writerow([r['f'], r['label'], r['how'], r['seen'], f"{r['share'] * 100:.2f}", r['why'], r['up']])
    e = html.escape; clock = lambda t: 'before it' if t is None else f'{int(t // 60)}:{int(t % 60):02d}'
    def table(cols, body): return '<div class=t><table><tr>' + ''.join(f'<th>{c}</th>' for c in cols) + '</tr>' + ''.join('<tr>' + ''.join(f'<td>{c}</td>' for c in b) + '</tr>' for b in body) + '</table></div>' if body else '<p>None.</p>'
    fn = lambda r: f"<code>{e(r['f'])}</code>"
    slow = [(clock(w['t']), f"{w['slowest']:.0f} ms", e(LEVELS.get(int(w['level']), str(int(w['level']))))) for n, w in enumerate(ws)
            if w['slowest'] >= 50 and n > 0 and not any(k in cond['a level loads'] for k in (n,))]
    loading = lambda t: any(abs(ws[n]['t'] - t) < 1 for n in cond['a level loads'])
    pauses = [(clock(p['t']), f"{p['ms']} ms", e(LEVELS.get(p['level'], str(p['level']))) + (' (loading)' if loading(p['t'] + p['ms'] / 1000) else ''), e(pause_cause(p, names, known, game)))
              for p in sorted(head['pauses'], key=lambda p: -p['ms'])]
    faults = [(e(kind), clock(t), str(n), e(x)) for kind, t, n, x in picture_faults(found)]
    # While the ~ menu is open the game waits and pictures of the menu go on: the drawing thread is busy
    # presenting them, and the wait lasts a second or more. That is no freeze.
    menu = lambda c, ms: int(ms.split()[0]) >= 1000 and 'RenderWorker::ready_until' in c and 'vkgl::present' in c and 'loading' not in c
    paused = [p for p in pauses if '(loading)' not in p[2] and menu(p[3], p[1])]
    pauses = [p for p in pauses if p not in paused]
    crashes = [p for p in (HERE / 'data/crashes').glob('crash-*.txt') if scan.stat().st_ctime <= p.stat().st_mtime <= scan.stat().st_mtime + 120]
    leads = sorted((r for r in rows if unsure(r) and r['why']), key=lambda r: (-r['z'], -r['seen'])); hint = sorted((r for r in rows if unsure(r) and not r['why']), key=lambda r: -r['seen'])
    sure = sorted((r for r in rows if not unsure(r)), key=lambda r: -r['self'])
    errors = [(kind, clock(t), str(n), e(x)) for x, (n, t, kind) in sorted(found.items(), key=lambda i: i[1][2] != 'error')]
    long = ws[-1]['t'] if ws else 0
    keep_errors(scan.parent, scan.stem, long / 60, [(k, a, n, html.unescape(x)) for k, a, n, x in errors] + [('freeze', a, 1, html.unescape(f'FREEZE {ms} in {where}: {why}')) for a, ms, where, why in pauses if '(loading)' not in where][:20], crashes)
    page.write_text(f'''<!doctype html><meta charset=utf-8><meta name=viewport content="width=device-width"><title>{scan.stem}</title><style>
:root{{color-scheme:light dark}}body{{font:15px/1.5 system-ui;max-width:1200px;margin:2rem auto;padding:0 1rem}}h2{{margin-top:2.2rem}}.t{{overflow-x:auto}}table{{border-collapse:collapse;width:100%}}
td,th{{text-align:left;vertical-align:top;padding:.35rem .7rem;border-bottom:1px solid #8884}}code{{font-size:13px}}.n{{border-left:4px solid #d80;padding:.4rem 1rem}}</style>
<h1>Play scan, {scan.stem[5:].replace('_', ' at ')}</h1>
<p>{long / 60:.1f} minutes, {int(samples):,} samples, {len(rows):,} of the game's functions seen, {sum(map(unsure, rows)):,} of them with a label that is only a guess.{'' if end else ' The scan was cut short: the game closed without ending it.'}</p>
{f'<p class=n>{note}</p>' if note else ''}
<h2>Errors and warnings</h2>{'' if logfile else '<p>The log of this game was not found.</p>'}{table(['kind', 'at', 'times', 'what the log says'], errors)}
{'<p class=n>Crash reports: ' + ', '.join(e(str(p)) for p in crashes) + '</p>' if crashes else '<p>No crash.</p>'}
<h2>Freezes</h2><p>The picture stood still for 120 ms or more, the longest first, and what the two busy threads were in, the innermost first.</p>{table(['at', 'how long', 'where', 'in'], pauses[:60])}
{f'<p>Not counted: the game waited {len(paused)} times while its own menu (~) was open, ' + ', '.join(f'{a} for {int(ms.split()[0]) / 1000:.0f} s' for a, ms, _, _ in sorted(paused, key=lambda p: [int(x) if x.isdigit() else 0 for x in p[0].split(':')])) + '.</p>' if paused else ''}
<h2>Picture faults</h2><p>What the game itself noticed: frames that took too long to draw, pictures that were not there and parts left out.</p>{table(['what', 'at', 'times', 'what the log says'], faults[:80])}
<h2>Slow moments</h2><p>Frames that took 50 ms or more, level loads left out.</p>{table(['at', 'slowest frame', 'where'], slow[:60])}
<h2>Leads for names</h2><p>Functions whose label is a guess, and which ran mostly while one thing was going on. A lead, not proof: check the code before changing a label.</p>
{table(['function', 'label now', 'ran', 'called by'], [(fn(r), e(r['label']), e(r['why']), e(r['up'])) for r in leads[:300]])}
<h2>Guessed labels, seen without a pattern</h2>{table(['function', 'label now', 'half seconds seen', 'called by'], [(fn(r), e(r['label']), r['seen'], e(r['up'])) for r in hint[:300]])}
<h2>Known functions that took the most time</h2>{table(['function', 'label', '% of the time in it', 'ran'], [(fn(r), e(r['label']), f"{r['self'] * 100:.2f}", e(r['why'])) for r in sure[:100]])}
<p>All of them: {scan.stem}-leads.tsv. Functions that the compiler put inside another one show as that one, and short, rare ones can be missed.</p>''', encoding='utf8')

if __name__ == '__main__': main()

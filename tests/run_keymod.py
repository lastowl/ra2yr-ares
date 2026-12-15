#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-4-Clause
"""The Ares key tests: runs each case of tests/keymod/cases against stock Yuri's Revenge and writes a
pass/fail table.

    run_keymod.py [-j N] [case ...]          all cases (or those named), N at a time (default 3)
    run_keymod.py --list                     the cases and the keys each covers

A case (tests/keymod/cases/<name>.ini) is INI sections read over the stock rules: the runner makes a mod of
tests/keymod (mod.ini, Requires=Ares; MPModesMD.ini, whose Battle mode reads KEYMODE.INI) with the case as
KEYMODE.INI, and plays skirmish map 0 in it. Its header is `; <field>: <value>` lines:
    keys:     the Ares keys it covers (comma separated)
    page:     the documentation page (https://ares-developers.github.io/Ares-docs/...)
    frames:   how long the game runs (default 600)
    orders:   RA2_NATIVE_ORDERS for the run (see redalert2-modern's yr/glue/yr_harness.cpp)
    expect:   <regex> [:: <python expression>]   a line of the log the run must show; the expression may use
              m (the last match's groups, numbers where they parse), M (every match's), and c / C (the same in
              the control run: the same orders with an empty KEYMODE.INI). Several expect lines: all must hold.
    reject:   <regex>   a line the run must not show
    control:  no        no control run (the expressions do not use c)
    env:      NAME=VALUE ...   more environment for the run (e.g. RA2_NATIVE_SAVE_AT=450,X.SAV RA2_NATIVE_LOAD_AT=500,X.SAV)
A run also fails when it does not reach its frames (a crash, a stall).

Environment:
    KEYMOD_APP   the built RA2YR.app (with Ares)            KEYMOD_DATA  the Yuri's Revenge folder
    KEYMOD_OUT   where the runs and the table go (default ./keymod-out)
Writes <out>/results.csv and <out>/results.md (key, case, page, result), and lists the documented keys
(tests/keymod/doc_keys.csv) that no case covers in <out>/untested.csv.
"""
import concurrent.futures, csv, os, re, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
MOD = os.path.join(HERE, 'keymod')
CASES = os.path.join(MOD, 'cases')

SETTINGS = ('[Intro]\nPlay=no\n\n[MultiPlayer]\nSide=Americans\nColor=0\n\n[Skirmish]\nGameMode=1\nScenIndex=0\n'
            'GameSpeed=1\nCredits=10000\nUnitCount=10\nShortGame=no\nSuperWeaponsAllowed=yes\nBuildOffAlly=yes\n'
            'MCVRepacks=yes\nCratesAppear=no\nSlot01=6,-2,-2\nSlot02=1,-2,-2\nSlot03=1,-2,-2\nSlot04=1,-2,-2\nSlot05=1,-2,-2\nSlot06=1,-2,-2\nSlot07=1,-2,-2\n')
CLICKS = 's1+1000 click 720 220\ns2+1000 click 720 304\ns3+2000 click 720 262\n'


def parse_case(path):
    head, body = {}, []
    expects, rejects = [], []
    for line in open(path, encoding='utf-8'):
        m = re.match(r';\s*(\w+):\s*(.*)$', line.rstrip('\n'))
        if m and not body:
            k, v = m.group(1).lower(), m.group(2).strip()
            if k == 'expect': expects.append(v)
            elif k == 'reject': rejects.append(v)
            else: head[k] = v
            continue
        if line.strip() and not line.lstrip().startswith(';'):
            body.append(line.rstrip('\n'))
    head['expects'], head['rejects'], head['body'] = expects, rejects, body
    head['name'] = os.path.splitext(os.path.basename(path))[0]
    return head


def run(case, work, with_case):
    app, data = os.environ['KEYMOD_APP'], os.environ['KEYMOD_DATA']
    shutil.rmtree(work, ignore_errors=True)
    for d in ('w', 'home', 'mod'):
        os.makedirs(os.path.join(work, d))
    for f in ('mod.ini', 'MPModesMD.ini'):
        shutil.copy(os.path.join(MOD, f), os.path.join(work, 'mod', f))
    open(os.path.join(work, 'mod', 'KEYMODE.INI'), 'w', encoding='latin-1').write(
        '\n'.join(case['body']) + '\n' if with_case else '\n')
    for n in ('RA2MD.INI',):
        open(os.path.join(work, 'w', n), 'w').write(SETTINGS)
    open(os.path.join(work, 'input.script'), 'w').write(CLICKS)
    env = dict(os.environ, RA2_GAME_EXE=os.path.join(data, 'game.exe'), RA2_NATIVE_MOVIE_SKIP='1',
               RA2_NATIVE_IGNORE_FOCUS='1', RA2_NATIVE_NO_CRASH_DIALOG='1', RA2_NATIVE_NO_RELAUNCH='1',
               HOME=os.path.join(work, 'home'), RA2_NATIVE_ARES='1', RA2_NATIVE_ARES_LOG='1',
               RA2_NATIVE_ORDERS=case.get('orders', ''),
               RA2_NATIVE_SETTINGS=os.path.join(work, 'settings'))
    for pair in case.get('env', '').split():
        name, _, value = pair.partition('=')
        env[name] = value
    open(env['RA2_NATIVE_SETTINGS'], 'w').write('')
    frames = case.get('frames', '600')
    cmd = [os.path.join(app, 'Contents', 'MacOS', 'RA2'), '--game=yr', '--data-dir', data, '--run-to=frames',
           '--frames=' + frames, '--run-seconds=' + os.environ.get('KEYMOD_SECONDS', '240'),
           '--write-dir=' + os.path.join(work, 'w'), '--game-args=-noaudio',
           '--input-script=' + os.path.join(work, 'input.script'), '--mod=' + os.path.join(work, 'mod')]
    with open(os.path.join(work, 'run.log'), 'w') as log:
        rc = subprocess.call(cmd, cwd=work, env=env, stdout=log, stderr=subprocess.STDOUT)
    text = open(os.path.join(work, 'run.log'), encoding='utf-8', errors='replace').read()
    m = re.findall(r'frames run (\d+)', text)
    return text, (int(m[-1]) if m else 0) >= int(frames), rc


def num(g):
    out = []
    for x in g:
        try:
            out.append(int(x))
        except (TypeError, ValueError):
            try:
                out.append(float(x))
            except (TypeError, ValueError):
                out.append(x)
    return out


def check(case, out):
    work = os.path.join(out, 'runs', case['name'])
    text, reached, _ = run(case, os.path.join(work, 'case'), True)
    if not reached:
        return 'FAIL', 'did not reach %s frames' % case.get('frames', '600')
    ctext = None
    if case.get('control', 'yes').lower() != 'no' and any('::' in e and re.search(r'\b[cC]\b', e.split('::', 1)[1]) for e in case['expects']):
        ctext, creached, _ = run(case, os.path.join(work, 'control'), False)
        if not creached:
            return 'FAIL', 'control run did not reach its frames'
    for e in case['expects']:
        rx, expr = (e.split('::', 1) + [''])[:2]
        rx, expr = rx.strip(), expr.strip()
        ms = list(re.finditer(rx, text, re.M))
        if not ms:
            return 'FAIL', 'no line /%s/' % rx
        if expr:
            mg = num(ms[-1].groups())
            M = [num(x.groups()) for x in ms]
            cg, C = None, []
            if ctext is not None:
                cm = list(re.finditer(rx, ctext, re.M))
                cg = num(cm[-1].groups()) if cm else None
                C = [num(x.groups()) for x in cm]
            try:
                ok = eval(expr, {'min': min, 'max': max, 'abs': abs, 'len': len},
                          {'m': mg, 'c': cg, 'M': M, 'C': C})
            except Exception as x:
                return 'FAIL', '%s: %s (m=%s c=%s)' % (expr, x, mg, cg)
            if not ok:
                return 'FAIL', '%s is false (m=%s c=%s)' % (expr, mg, cg)
    for r in case['rejects']:
        if re.search(r, text, re.M):
            return 'FAIL', 'line /%s/ shown' % r
    return 'PASS', ''


def main():
    args = sys.argv[1:]
    jobs = 3
    if args[:1] == ['-j']:
        jobs, args = int(args[1]), args[2:]
    cases = [parse_case(os.path.join(CASES, f)) for f in sorted(os.listdir(CASES)) if f.endswith('.ini')]
    if args[:1] == ['--list']:
        for c in cases:
            print('%-28s %s' % (c['name'], c.get('keys', '')))
        return
    if args:
        cases = [c for c in cases if c['name'] in args]
    for v in ('KEYMOD_APP', 'KEYMOD_DATA'):
        if not os.environ.get(v):
            sys.exit('%s is not set (see --help)' % v)
    out = os.path.abspath(os.environ.get('KEYMOD_OUT', 'keymod-out'))
    os.makedirs(out, exist_ok=True)
    with concurrent.futures.ThreadPoolExecutor(jobs) as ex:
        results = dict(zip([c['name'] for c in cases], ex.map(lambda c: check(c, out), cases)))
    rows = []
    for c in cases:
        res, why = results[c['name']]
        print('%-28s %s %s' % (c['name'], res, why), flush=True)
        for k in [k.strip() for k in c.get('keys', '').split(',') if k.strip()]:
            rows.append((k, c['name'], c.get('page', ''), res, why))
    with open(os.path.join(out, 'results.csv'), 'w', newline='') as f:
        w = csv.writer(f)
        w.writerow(['key', 'case', 'page', 'result', 'detail'])
        w.writerows(rows)
    with open(os.path.join(out, 'results.md'), 'w') as f:
        f.write('| key | case | result | detail | page |\n|---|---|---|---|---|\n')
        for r in rows:
            f.write('| `%s` | %s | %s | %s | %s |\n' % (r[0], r[1], r[3], r[4].replace('|', '/'), r[2]))
    covered = {r[0].lower() for r in rows}
    docs = os.path.join(MOD, 'doc_keys.csv')
    if os.path.exists(docs):
        with open(os.path.join(out, 'untested.csv'), 'w', newline='') as f:
            w = csv.writer(f)
            w.writerow(['section', 'key', 'default', 'page'])
            for r in csv.DictReader(open(docs)):
                if r['key'].lower() not in covered:
                    w.writerow([r['section'], r['key'], r['default'], r['page']])
    print('%d of %d cases passed; table: %s' % (sum(1 for r in results.values() if r[0] == 'PASS'), len(results),
                                                 os.path.join(out, 'results.md')))


if __name__ == '__main__':
    if '--help' in sys.argv or '-h' in sys.argv:
        print(__doc__)
    else:
        main()

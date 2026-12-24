#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-4-Clause
"""Mod soak: plays a large mod (Mental Omega, Red Resurrection; any Ares mod) with Ares unattended on the Mac and
looks for crashes before players do. The mod and the game are read from the paths given; nothing of theirs is kept
here.

Each run starts a skirmish (the main menu's Single Player > Skirmish, Superweapons on, Start; SOAK_CLICKS), hands the
player's side to the computer (the harness's `autopilot`) and lets the game run at full speed for SOAK_FRAMES loop
frames. Kinds of run (SOAK_KINDS, comma separated; all by default):

  ai        two computer players build and fight (the AI's own choices: superweapons, gas, mind control, ...);
  spawn     as ai, and a share of the mod's infantry, vehicles and aircraft ([InfantryTypes], [VehicleTypes],
            [AircraftTypes] of its rules INI) is placed for both sides near the player's base and sent to hunt, so
            every unit's weapons and Ares features are used within a few runs (SOAK_CHUNK types a run);
  saveload  as spawn, saved mid-fight (RA2_NATIVE_SAVE_AT), then a second process starts a skirmish, loads that
            save (RA2_NATIVE_LOAD_AT) and plays on: pointers a load leaves stale (2026-12-22: a gas cloud's
            owner) crash here;
  fx        every animation, particle system and weapon the mod has (the game's own lists, so the ones only an INI
            line names are there too), a few every 6 frames, played on the units of both sides placed together
            (the harness's `fx` order: an animation on a unit, a particle system owned by the other side, a
            weapon's projectile falling on it); saved part way through and loaded into a second process, as
            saveload. Most crashes so far were in particle, animation and warhead code, which the AI reaches
            only by chance;
  fxsave    as fx, and inside the one process the game is saved and loaded again and again while the effects are
            alive (the harness's `save` and `load` orders: every 400 frames a save, 200 frames later that save
            loaded; a load winds the orders back, so the save after it is of a game just loaded): bullets in
            flight, gas, chrono warps, mind control and parasites saved, restored and saved again;
  corrupt   a save made as spawn's, then damaged copies of it loaded one by one into a running skirmish: empty,
            cut short (as a save the system killed half written), bytes flipped, junk. A load may refuse them
            but must not crash, nor may the game played on after it (a cut or empty save that crashes fails;
            a flipped one that crashes is CHECK: real saves are seldom flipped);
  crossmod  a save of another mod (SOAK_OTHER_MOD; `none`: the game without a mod) loaded under SOAK_MOD, as a
            player who switched mods and picked an old save.

A run fails on the crash handler's line (`crash: signal`), a list index outside its list (`vector: index`), a
non-zero exit, or too few frames (a hang). Each run's folder keeps its log; the table is SOAK_OUT/soak.tsv.

    SOAK_APP    the built RA2YR.app (with Ares)        SOAK_DATA  the Yuri's Revenge folder
    SOAK_MOD    the mod's folder                       SOAK_OUT   where the runs go (default ./mod-soak-out)
    SOAK_RUNS   runs of each kind (default 3)          SOAK_SEED  the first seed (default 1; each run the next)
    SOAK_FRAMES loop frames a run (default 9000)       SOAK_CHUNK types a spawn run places (default 24)
    SOAK_JOBS   runs at once (default 2)               SOAK_SECONDS  a run's wall-clock limit (default 420)
    SOAK_RULES  the mod's rules INI, when it is neither loose in its folder nor in a MIX file mixtool.py reads
    SOAK_OTHER_MOD  crossmod's other mod's folder, or `none` (default)
"""
import concurrent.futures
import os
import random
import re
import subprocess
import sys

# The menus at 800x600 (Yuri's Revenge's places, which Mental Omega keeps), as --input-script lines ("s<k>+<ms>": that
# long after the k-th dialog shown has settled): Single Player, Skirmish, then on the skirmish screen its Superweapons
# box (off by default) and Start Game. A mod with hundreds of maps fills that screen's lists for a few seconds.
CLICKS = 's1+1000 click 720 220; s2+1000 click 720 304; s3+3000 click 80 380; s3+6000 click 720 262'
SAVE_FRAME, LOAD_FRAME = 4200, 1500     # loop frames: well into the game; the second run's skirmish has started
FAIL = [(re.compile(r'crash: signal.*'), 'crash'), (re.compile(r'vector: index.*'), 'list index'),
        (re.compile(r'Fatal|fatal error.*'), 'fatal')]


def rules_path(mod, out):
    """The mod's rules INI: SOAK_RULES, else loose in its folder, else taken out of its MIX files (tools/mixtool.py)
    into the runs' folder. Its name is the one its mod.ini renames RULESMD.INI to."""
    if os.environ.get('SOAK_RULES'):
        return os.environ['SOAK_RULES']
    names = {n.lower(): n for n in os.listdir(mod)}
    want = 'rulesmd.ini'
    if names.get('mod.ini'):
        for line in open(os.path.join(mod, names['mod.ini']), errors='replace'):
            m = re.match(r'\s*RULESMD\.INI\s*=\s*(\S+)', line, re.I)
            if m:
                want = m.group(1).lower()
    if want in names:
        return os.path.join(mod, names[want])
    tool = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'tools', 'mixtool.py')
    mixes = sorted(os.path.join(mod, n) for n in os.listdir(mod) if n.lower().endswith('.mix'))
    dest = os.path.join(out, want.upper())
    for mix in reversed(mixes):     # expandmo99 ahead of expandmo95, as the game reads them
        if subprocess.call([sys.executable, '-I', tool, 'get', mix, want, dest], stdout=subprocess.DEVNULL,
                           stderr=subprocess.DEVNULL) == 0 and os.path.exists(dest):
            return dest
    return None


def rules_types(rules):
    """The unit types in a rules INI's [InfantryTypes], [VehicleTypes] and [AircraftTypes] lists, in order."""
    if not rules:
        return []
    out, section = [], None
    for line in open(rules, errors='replace'):
        line = line.split(';', 1)[0].strip()
        if line.startswith('['):
            section = line.strip('[]').lower()
            continue
        if section in ('infantrytypes', 'vehicletypes', 'aircrafttypes') and '=' in line:
            t = line.split('=', 1)[1].strip()
            if t and t not in out:
                out.append(t)
    return out


def orders_for(kind, types, seed, chunk):
    orders = ['+60 autopilot']
    if kind == 'fx':
        # Both sides' units together (a varied set each seed), then the lists played on them from frame 1200.
        start = ((seed - 1) * 12) % max(1, len(types))
        for i, t in enumerate(types[start:start + 12]):
            orders.append('+%d spawn %s %d %d' % (700 + i, t, 2 + i % 4, 2 + i // 4))
            orders.append('+%d spawn %s enemy' % (700 + i, t))
        # fresh units for both sides every 300 frames, so the effects always have targets and no side is beaten
        for i, t in enumerate(types[start:start + 4]):
            orders.append('+%d/300 spawn %s %d %d' % (1300 + i, t, 3 + i, 3))
            orders.append('+%d/300 spawn %s enemy far' % (1300 + i, t))
        orders += ['+1150/240 shield 300', '+1200/6 fx anim 4', '+1203/6 fx psys 2', '+1205/6 fx weapon 4']
        return '; '.join(orders)
    if kind == 'fxsave':
        orders = orders_for('fx', types, seed, chunk).split('; ')
        orders += ['+1500/400 save FXLOOP.SAV', '+1700/400 load FXLOOP.SAV']
        return '; '.join(orders)
    if kind in ('spawn', 'saveload', 'corrupt', 'crossmod') and types:
        start = ((seed - 1) * chunk) % len(types)
        pick = [types[(start + i) % len(types)] for i in range(min(chunk, len(types)))]
        frame = 900
        for i, t in enumerate(pick):
            orders.append('+%d spawn %s %d %d' % (frame + i, t, 3 + i % 6, 3 + i // 6))
            orders.append('+%d spawn %s enemy far' % (frame + i, t))
        orders.append('+%d hunt' % (frame + len(pick) + 30))
    return '; '.join(orders)


def run_one(app, data, mod, work, seed, frames, seconds, orders, extra):
    os.makedirs(os.path.join(work, 'home'), exist_ok=True)
    os.makedirs(os.path.join(work, 'w'), exist_ok=True)
    clicks = os.environ.get('SOAK_CLICKS', CLICKS)
    open(os.path.join(work, 'input.script'), 'w').write(''.join(c.strip() + '\n' for c in clicks.split(';')))
    settings = os.path.join(work, 'settings')
    if not os.path.exists(settings):
        open(settings, 'w').write('')
    env = dict(os.environ, RA2_NATIVE_MOVIE_SKIP='1',
               RA2_NATIVE_IGNORE_FOCUS='1', RA2_NATIVE_NO_CRASH_DIALOG='1', RA2_NATIVE_NO_RELAUNCH='1',
               HOME=os.path.join(work, 'home'), RA2_NATIVE_ARES='1', RA2_NATIVE_ORDERS=orders,
               RA2_NATIVE_SOAK_SEED=str(seed), RA2_NATIVE_SOAK_SPEED='0', RA2_NATIVE_SETTINGS=settings, **extra)
    cmd = [os.path.join(app, 'Contents', 'MacOS', 'RA2'), '--game=yr', '--data-dir', data, '--run-to=frames',
           '--frames=%d' % frames, '--run-seconds=%d' % seconds, '--write-dir=' + os.path.join(work, 'w'),
           '--game-args=-noaudio', '--input-script=' + os.path.join(work, 'input.script')]
    if mod:
        cmd.append('--mod=' + mod)
    log = os.path.join(work, 'run.log')
    with open(log, 'w') as f:
        try:
            rc = subprocess.call(cmd, cwd=work, env=env, stdout=f, stderr=subprocess.STDOUT, timeout=seconds + 60)
        except subprocess.TimeoutExpired:
            rc = 'timeout'
    return rc, log


def verdict(rc, log, frames):
    text = open(log, errors='replace').read()
    for pattern, what in FAIL:
        m = pattern.search(text)
        if m:
            return 'FAIL', '%s: %s' % (what, m.group(0)[:160])
    run = re.findall(r'run-to:\s+frames run (\d+)', text)
    done = int(run[-1]) if run else 0
    if 'MPScoreScreen' in text or 'Do_Lose' in text or 'Do_Win' in text:
        # The game ended (a side was beaten) and the score screen waited out the time limit: nothing crashed.
        return 'ok', 'game ended at %d frames' % done
    loads = re.findall(r'harness-load: frame \d+: (loaded|load failed)', text)
    saves = re.findall(r'harness-save: frame \d+: (saved|save failed)', text)
    note = ''
    if len(loads) > 1 or len(saves) > 1:
        note = ', %d saves, %d loads' % (saves.count('saved'), loads.count('loaded'))
    if 'stopped: time limit' in text:
        # Too slow or stuck: the frames reached tell which (a hang stops counting early).
        return ('FAIL' if done < frames // 4 else 'CHECK'), 'time limit at %d of %d frames%s' % (done, frames, note)
    if rc != 0:
        return 'FAIL', 'exit %s at %d frames%s' % (rc, done, note)
    return 'ok', '%d frames%s' % (done, note)


def find_save(w, name):
    found = [os.path.join(r, n) for r, _, ns in os.walk(w) for n in ns if n.upper() == name]
    return found[0] if found else None


def load_into(app, data, mod, work, seed, frames, seconds, src, orders):
    """A skirmish started from the menus, the save at src loaded into it at LOAD_FRAME, then played on."""
    os.makedirs(os.path.join(work, 'w'), exist_ok=True)
    # the save goes where the game writes saves: the folder the first process wrote it in, under w/
    rel = src.split(os.sep + 'w' + os.sep, 1)[1]
    dest = os.path.join(work, 'w', os.path.dirname(rel))
    os.makedirs(dest, exist_ok=True)
    with open(src, 'rb') as s, open(os.path.join(dest, 'SOAKSAVE.SAV'), 'wb') as d:
        d.write(s.read())
    return run_one(app, data, mod, work, seed, frames, seconds, orders,
                   {'RA2_NATIVE_LOAD_AT': '%d,SOAKSAVE.SAV' % LOAD_FRAME})


def damaged(good, seed):
    """Damaged copies of a save: (name, bytes, serious). serious: a crash on it fails the run (it happens to
    players: a save cut short); otherwise a crash is CHECK."""
    rnd = random.Random(seed)
    n = len(good)
    out = [('empty', b'', True), ('header-only', good[:min(n, 1024)], True)]
    for pct in (5, 25, 50, 75, 95, 99):
        out.append(('cut-%d%%' % pct, good[:n * pct // 100], True))
    for k in range(3):
        b = bytearray(good)
        for _ in range(8):
            i = rnd.randrange(min(n, 4096), n) if n > 4096 else rnd.randrange(n)
            b[i] ^= 1 << rnd.randrange(8)
        out.append(('flip-%d' % k, bytes(b), False))
    out.append(('junk', bytes(rnd.randrange(256) for _ in range(n)), False))
    out.append(('junk-header', good[:min(n, 1024)] + bytes(rnd.randrange(256) for _ in range(max(0, n - 1024))), False))
    return out


def soak(job):
    app, data, mod, out, kind, seed, frames, seconds, chunk, types = job
    work = os.path.join(out, '%s-%03d' % (kind, seed))
    orders = orders_for(kind, types, seed, chunk)
    if kind == 'corrupt':
        return corrupt(app, data, mod, work, seed, frames, seconds, orders)
    if kind == 'crossmod':
        return crossmod(app, data, mod, work, seed, frames, seconds, orders, types)
    if kind not in ('saveload', 'fx'):
        rc, log = run_one(app, data, mod, work, seed, frames, seconds, orders, {})
        return kind, seed, verdict(rc, log, frames), log
    # First process: the fight, saved mid-way (it plays on to SOAK_FRAMES, so the save's own frame is covered too).
    rc, log = run_one(app, data, mod, work + '-a', seed, frames, seconds, orders,
                      {'RA2_NATIVE_SAVE_AT': '%d,SOAKSAVE.SAV' % SAVE_FRAME})
    v = verdict(rc, log, frames)
    if v[0] == 'FAIL':
        return kind, seed, v, log
    save = os.path.join(work + '-a', 'w', 'SOAKSAVE.SAV')
    found = [os.path.join(r, n) for r, _, ns in os.walk(os.path.join(work + '-a', 'w')) for n in ns
             if n.upper() == 'SOAKSAVE.SAV']
    if not found:
        return kind, seed, ('FAIL', 'no save written at loop frame %d' % SAVE_FRAME), log
    # Second process: a skirmish started the same way, the save loaded into it, then played on with the AI.
    b = work + '-b'
    os.makedirs(os.path.join(b, 'w'), exist_ok=True)
    dest_dir = os.path.join(b, 'w', os.path.relpath(os.path.dirname(found[0]), os.path.join(work + '-a', 'w')))
    os.makedirs(dest_dir, exist_ok=True)
    with open(found[0], 'rb') as s, open(os.path.join(dest_dir, 'SOAKSAVE.SAV'), 'wb') as d:
        d.write(s.read())
    again = '+60 autopilot; +200 hunt' if kind != 'fx' else '+60 autopilot; +90/240 shield 300; +100/6 fx anim 4; +103/6 fx psys 2; +105/6 fx weapon 4'
    rc, log = run_one(app, data, mod, b, seed + 1000, frames, seconds, again,
                      {'RA2_NATIVE_LOAD_AT': '%d,SOAKSAVE.SAV' % LOAD_FRAME})
    return kind, seed, verdict(rc, log, frames), log


def make_save(app, data, mod, work, seed, frames, seconds, orders, at):
    """A process that plays to `at` frames and saves there: the save's path, or None (and the log)."""
    rc, log = run_one(app, data, mod, work, seed, at + 120, seconds, orders,
                      {'RA2_NATIVE_SAVE_AT': '%d,SOAKSAVE.SAV' % at})
    return find_save(os.path.join(work, 'w'), 'SOAKSAVE.SAV'), log


def corrupt(app, data, mod, work, seed, frames, seconds, orders):
    save, log = make_save(app, data, mod, work + '-a', seed, frames, seconds, orders, 2400)
    if save is None:
        return 'corrupt', seed, ('FAIL', 'no save written'), log
    good = open(save, 'rb').read()
    results, worst = [], ('ok', None)
    for name, data_, serious in damaged(good, seed):
        bad = os.path.join(work, 'saves', name + '.SAV')
        os.makedirs(os.path.dirname(bad), exist_ok=True)
        open(bad, 'wb').write(data_)
        # placed where the good save was, so the load finds it in the game's saves folder
        b = os.path.join(work, name)
        os.makedirs(b, exist_ok=True)
        rel = os.path.relpath(save, os.path.join(work + '-a', 'w'))
        dest = os.path.join(b, 'w', os.path.dirname(rel))
        os.makedirs(dest, exist_ok=True)
        open(os.path.join(dest, 'SOAKSAVE.SAV'), 'wb').write(data_)
        rc, blog = run_one(app, data, mod, b, seed, LOAD_FRAME + 900, seconds, '+60 autopilot',
                           {'RA2_NATIVE_LOAD_AT': '%d,SOAKSAVE.SAV' % LOAD_FRAME})
        v = verdict(rc, blog, LOAD_FRAME + 900)
        text = open(blog, errors='replace').read()
        how = 'refused' if 'load failed' in text else 'loaded' if 'harness-load: frame' in text else 'not tried'
        if v[0] == 'FAIL':
            state = 'FAIL' if serious else 'CHECK'
            if state == 'FAIL' or worst[0] == 'ok':
                worst = (state, blog)
            results.append('%s %s (%s)' % (name, state, v[1]))
        else:
            results.append('%s %s' % (name, how))
    open(os.path.join(work, 'summary.txt'), 'w').write('\n'.join(results) + '\n')
    return 'corrupt', seed, (worst[0], '; '.join(results)), worst[1] or os.path.join(work, 'summary.txt')


def crossmod(app, data, mod, work, seed, frames, seconds, orders, types):
    other = os.environ.get('SOAK_OTHER_MOD', 'none')
    other_mod = None if other == 'none' else other
    # the other game's own units only: a plain skirmish there (the types of this mod may not exist in it)
    save, log = make_save(app, data, other_mod, work + '-a', seed, frames, seconds, '+60 autopilot', 2400)
    if save is None:
        return 'crossmod', seed, ('FAIL', 'no save written under %s' % other), log
    rc, log = load_into(app, data, mod, work + '-b', seed + 1000, LOAD_FRAME + 1800, seconds, save, '+60 autopilot')
    v = verdict(rc, log, LOAD_FRAME + 1800)
    text = open(log, errors='replace').read()
    how = 'refused' if 'load failed' in text else 'loaded'
    return 'crossmod', seed, (v[0], '%s save %s: %s' % (os.path.basename(other.rstrip('/')), how, v[1])), log


def main():
    try:
        app, data, mod = os.environ['SOAK_APP'], os.environ['SOAK_DATA'], os.environ['SOAK_MOD']
    except KeyError as e:
        print('mod_soak: set %s (see the header)' % e.args[0], file=sys.stderr)
        return 64
    out = os.path.abspath(os.environ.get('SOAK_OUT', 'mod-soak-out'))
    runs = int(os.environ.get('SOAK_RUNS', '3'))
    first = int(os.environ.get('SOAK_SEED', '1'))
    frames = int(os.environ.get('SOAK_FRAMES', '9000'))
    seconds = int(os.environ.get('SOAK_SECONDS', '420'))
    chunk = int(os.environ.get('SOAK_CHUNK', '24'))
    jobs = int(os.environ.get('SOAK_JOBS', '2'))
    kinds = [k for k in os.environ.get('SOAK_KINDS', 'fx,ai,spawn,saveload').split(',') if k]
    os.makedirs(out, exist_ok=True)
    types = rules_types(rules_path(mod, out))
    print('mod_soak: %s, %d unit types, %d run(s) of %s' % (os.path.basename(mod.rstrip('/')), len(types), runs,
                                                           '/'.join(kinds)))
    os.makedirs(out, exist_ok=True)
    work = [(app, data, mod, out, k, first + i, frames, seconds, chunk, types) for k in kinds for i in range(runs)]
    failed = 0
    with open(os.path.join(out, 'soak.tsv'), 'w') as table, \
            concurrent.futures.ThreadPoolExecutor(max_workers=jobs) as pool:
        for kind, seed, (state, why), log in pool.map(soak, work):
            failed += state == 'FAIL'
            line = '%s\t%d\t%s\t%s\t%s' % (kind, seed, state, why, log)
            table.write(line + '\n')
            table.flush()
            print(line)
    print('mod_soak: %d of %d run(s) failed' % (failed, len(work)))
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())

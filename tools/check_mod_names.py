#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Checks the names the game and Ares code look up by a fixed string (Anim_From_Name("PULSBALL"),
WeaponTypeClass::From_Name("ChemLauncher"), anim_named("SMOKEY"), ...) against a mod's own rules and
art INIs, and lists each name the mod does not define with every place in the code that uses it.

A name is defined when the rules INI's type list holds it or any rules or art setting names it (the game
makes a type for each name it reads). A missing name makes From_Name answer -1; code that indexes a type list with it unchecked
(AnimTypes[-1]) reads a junk pointer and crashes (the user's iPad, 2026-12-20: Mental Omega has no
PULSBALL, and its pulse cannons crashed the game). Each place listed is marked "checked" when the
lines after the lookup test the index (or the helper does), else "UNCHECKED": those are the ones
to guard.

    check_mod_names.py <mod folder> [<rules ini name> <art ini name>] [--src <dir> ...]

The rules and art INIs are read as loose files in the mod folder, or from the folder's MIX
archives (tools/mixtool.py; Mental Omega: RULESMO.INI, ARTMO.INI). Default names: RULESMD.INI,
ARTMD.INI. Default --src: ../src (Ares), the game's source as the combined repo's iOS build generated it
(its fixups applied; else vendor/ra2-decomp/src) and yr/glue. Nothing is written; the mod's files stay where they are.
"""
import collections, glob, os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import mixtool  # noqa: E402

# The rules INI list each type's names are registered in ([Animations]=... in the rules INI).
LISTS = {'Anim': 'ANIMATIONS', 'Aircraft': 'AIRCRAFTTYPES', 'Unit': 'VEHICLETYPES', 'Building': 'BUILDINGTYPES',
         'Infantry': 'INFANTRYTYPES', 'HouseType': 'COUNTRIES', 'Warhead': 'WARHEADS', 'Particle': 'PARTICLES',
         'ParticleSystem': 'PARTICLESYSTEMS', 'Super': 'SUPERWEAPONTYPES'}
LOOKUP = re.compile(r'\b(?:(\w+)TypeClass::From_Name|(Anim)_From_Name|(anim|aircraft|house|weapon|warhead)_named)'
                    r'\("([\w\-]+)"\)')
ALIASES = {'anim': 'Anim', 'aircraft': 'Aircraft', 'house': 'HouseType', 'House': 'HouseType', 'weapon': 'Weapon',
           'warhead': 'Warhead', 'SuperWeapon': 'Super'}


def ini_text(folder, name):
    for f in os.listdir(folder):
        if f.upper() == name.upper():
            return open(os.path.join(folder, f), 'rb').read()
    for mix in sorted(glob.glob(os.path.join(folder, '*.mix')) + glob.glob(os.path.join(folder, '*.MIX'))):
        try:
            stack = [mixtool.Mix(open(mix, 'rb').read(), mix)]
            while stack:
                m = stack.pop()
                data = m.get(name)
                if data:
                    return data
                stack.extend(m.nested())
        except Exception:
            continue
    return None


def sections(raw):
    secs = collections.defaultdict(list)
    cur = None
    for line in raw.decode('latin-1').splitlines():
        line = line.split(';', 1)[0].strip()
        if not line:
            continue
        if line.startswith('[') and ']' in line:
            cur = line[1:line.index(']')].strip().upper()
            secs[cur]
        elif cur and '=' in line:
            secs[cur].append(line.split('=', 1)[1].strip().upper())
    return secs


def referenced(secs, name):
    """Any setting naming it (Weapon=, Explosion=, Next=, ...): the game makes a type for a name it reads
    (Find_Or_Make), so a name outside the type list is still defined when something refers to it."""
    n = name.upper()
    return any(n in [p.strip() for p in v.split(',')] for vals in secs.values() for v in vals)


def defined(rules, art, kind, name):
    n = name.upper()
    if kind == 'Weapon':
        return n in rules
    key = LISTS.get(kind)
    if key is None:
        return None
    return n in set(rules.get(key, [])) or referenced(rules, name) or (kind == 'Anim' and referenced(art, name))


def checked(lines, i, name):
    """Whether the lookup on line i is tested before use: a helper that checks (anim_named and the like),
    or its result kept in a variable that one of the next five lines compares (-1, >= 0, < 0, <
    Count()). Used straight as an index (AnimTypes[...From_Name("X")]) is unchecked."""
    line = lines[i]
    if re.search(r'_named\("%s"\)' % re.escape(name), line):
        return True
    m = re.search(r'(\w+)\s*=\s*[\w:]*From_Name\("%s"\)' % re.escape(name), line)
    if not m:
        return False
    names = {m.group(1)}
    window = lines[i:i + 12]
    for w in window[1:]:   # one step on: a value chosen from it (meteor = roll ? met_large : met_small)
        for n in list(names):
            a = re.search(r'(\w+)\s*=\s*[^;=]*\b%s\b' % re.escape(n), w)
            if a:
                names.add(a.group(1))
    text = ' '.join(window)
    return any(re.search(r'\b%s\s*(!=\s*-1|==\s*-1|>=\s*0|<\s*0|!=\s*ANIM_NONE|==\s*ANIM_NONE)' % re.escape(n), text)
               for n in names)


def main():
    args = sys.argv[1:]
    srcs = []
    if '--src' in args:
        k = args.index('--src')
        srcs, args = args[k + 1:], args[:k]
    if not args:
        print(__doc__)
        return 64
    folder = args[0]
    rules_name, art_name = (args[1], args[2]) if len(args) >= 3 else ('RULESMD.INI', 'ARTMD.INI')
    if not srcs:
        # The game's source as the build compiles it (yr/fixups.json and this repo's fixups.json applied):
        # an iOS build with Ares has both; else the plain tree.
        combined = os.path.join(HERE, '..', '..', 'combined')
        gen = os.path.join(combined, 'build', 'ios-device', 'gen-yr', 'units')
        game = gen if os.path.isdir(gen) else os.path.join(combined, 'vendor', 'ra2-decomp', 'src')
        srcs = [os.path.join(HERE, '..', 'src'), game, os.path.join(combined, 'yr', 'glue')]
        print('game source: %s' % os.path.relpath(game, os.path.join(HERE, '..', '..')))
    raw = ini_text(folder, rules_name)
    if raw is None:
        print('no %s in %s (loose or in its MIX archives)' % (rules_name, folder))
        return 1
    rules = sections(raw)
    art_raw = ini_text(folder, art_name)
    art = sections(art_raw) if art_raw else {}
    uses = collections.defaultdict(list)
    for src in srcs:
        for path in sorted(glob.glob(os.path.join(src, '**', '*.c*'), recursive=True)):
            lines = open(path, errors='replace').read().splitlines()
            for i, line in enumerate(lines):
                for m in LOOKUP.finditer(line):
                    kind = next(g for g in m.groups()[:3] if g)
                    kind = ALIASES.get(kind, kind)
                    uses[(kind, m.group(4))].append((os.path.relpath(path, os.path.join(HERE, '..', '..')), i + 1,
                                                     checked(lines, i, m.group(4))))
    missing = unknown = 0
    for (kind, name), where in sorted(uses.items()):
        ok = defined(rules, art, kind, name)
        if ok is None:
            unknown += 1
            continue
        if ok:
            continue
        missing += 1
        print('%s %s: not in the mod' % (kind, name))
        for path, line, safe in where:
            print('    %-9s %s:%d' % ('checked' if safe else 'UNCHECKED', path, line))
    print('%d names looked up, %d not defined by the mod, %d of a kind not checked here' % (len(uses), missing, unknown))
    return 0


if __name__ == '__main__':
    sys.exit(main())

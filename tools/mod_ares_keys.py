#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Which Ares features a mod uses: every INI key the mod sets that Ares (Antares) reads and the
original game does not, grouped by the Antares area that reads it, with how many sections set it.

    mod_ares_keys.py <antares/src> <decomp/src> <mod ini> [...]  [--csv out.csv]
"""
import argparse, collections, csv, os, re

LIT = re.compile(r'"([A-Za-z][A-Za-z0-9_.%#]*)"')
READ_LINE = re.compile(r'\.Read\w*\(|Read(?:String|Bool|Integer|Double|Float|Color|Armor|Dir)\w*\(|->Read\w*\(|INI_EX|ReadKey|GetKey|parser\.|exINI')


def ares_keys(root):
    """{key or pattern: area} for the string literals on Antares's INI-reading lines."""
    out = {}
    for dirpath, _, files in os.walk(root):
        for f in files:
            if not f.endswith(('.cpp', '.h')):
                continue
            path = os.path.join(dirpath, f)
            rel = os.path.relpath(path, root)
            area = rel.split(os.sep)[1] if rel.startswith('Ext' + os.sep) else rel.split(os.sep)[0].replace('.cpp', '')
            for line in open(path, errors='replace'):
                if not READ_LINE.search(line) and 'snprintf' not in line and 'sprintf' not in line:
                    continue
                for k in LIT.findall(line):
                    if len(k) < 3 or k.endswith(('.ini', '.INI', '.mix', '.MIX', '.shp', '.SHP')):
                        continue
                    out.setdefault(k, area)
    return out


def game_keys(root):
    """The original game's key literals (decompiled source)."""
    keys = set()
    for dirpath, _, files in os.walk(root):
        for f in files:
            if f.endswith(('.cpp', '.h')):
                for k in LIT.findall(open(os.path.join(dirpath, f), errors='replace').read()):
                    keys.add(k.lower())
    return keys


def pattern(k):
    if '%' not in k:
        return None
    rx = re.sub(r'%0?\d*d', r'\\d+', re.escape(k).replace('\\%', '%'))
    rx = rx.replace('%s', '.+')
    return re.compile('^' + rx + '$', re.I)


def mod_keys(paths):
    """{key: number of sections setting it}, list sections (numbered keys) left out."""
    counts = collections.Counter()
    for p in paths:
        for line in open(p, encoding='latin-1'):
            line = line.split(';', 1)[0].strip()
            if not line or line.startswith('[') or '=' not in line:
                continue
            k = line.split('=', 1)[0].strip()
            if k and not k.isdigit():
                counts[k] += 1
    return counts


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('antares')
    ap.add_argument('decomp')
    ap.add_argument('ini', nargs='+')
    ap.add_argument('--csv')
    a = ap.parse_args()
    ares = ares_keys(a.antares)
    game = game_keys(a.decomp)
    exact = {k.lower(): area for k, area in ares.items() if '%' not in k}
    pats = [(pattern(k), k, area) for k, area in ares.items() if '%' in k]
    used = mod_keys(a.ini)
    by_area = collections.defaultdict(list)
    unknown = []
    for k, n in used.items():
        kl = k.lower()
        if kl in exact and kl not in game:
            by_area[exact[kl]].append((k, n))
            continue
        hit = next(((src, area) for rx, src, area in pats if rx and rx.match(k)), None)
        if hit and kl not in game:
            by_area[hit[1]].append((k, n))
        elif kl not in game and kl not in exact:
            unknown.append((k, n))
    total = sum(n for rows in by_area.values() for _, n in rows)
    print('mod keys: %d distinct; Ares keys used: %d distinct, %d settings' % (
        len(used), sum(len(r) for r in by_area.values()), total))
    for area, rows in sorted(by_area.items(), key=lambda kv: -sum(n for _, n in kv[1])):
        rows.sort(key=lambda r: -r[1])
        print('  %-18s %5d settings, %3d keys: %s' % (area, sum(n for _, n in rows), len(rows),
              ', '.join('%s(%d)' % r for r in rows[:8])))
    unknown.sort(key=lambda r: -r[1])
    print('keys neither the game nor Ares reads by literal (%d; typos, comments, list keys, or keys Ares builds at run time):' % len(unknown))
    print('  ' + ', '.join('%s(%d)' % r for r in unknown[:40]))
    if a.csv:
        with open(a.csv, 'w', newline='') as fh:
            w = csv.writer(fh)
            w.writerow(['area', 'key', 'settings'])
            for area, rows in by_area.items():
                for k, n in rows:
                    w.writerow([area, k, n])
            for k, n in unknown:
                w.writerow(['?', k, n])


if __name__ == '__main__':
    main()

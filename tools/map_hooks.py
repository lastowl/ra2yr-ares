#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Maps Ares's hooks onto the port's decompiled Yuri's Revenge functions.

Ares (github.com/Ares-Developers/Ares) patches gamemd.exe at fixed addresses:
DEFINE_HOOK(address, name, size) and its variants. The port's decompiled functions
(vendor/ra2-decomp/src) carry their original addresses ("// FUNCTION: GAMEMD 0x...").
Each hook lands inside the function starting at or below its address; this lists
them, grouped by Ares area, so each can be re-done as a call in the port's source.

    map_hooks.py <ares-src-dir> [--decomp vendor/ra2-decomp/src] [--csv out.csv]
"""
import argparse, bisect, collections, csv, os, re, sys

HOOK = re.compile(r'^\s*DEFINE_(HOOK(?:_AGAIN)?|LJMP|JUMP|NAKED_HOOK|DISABLE_HOOK|PATCH\w*)\s*\(\s*(?:0x)?([0-9A-Fa-f]{5,8})\s*,\s*([A-Za-z_]\w*)?', re.M)
FUNC = re.compile(r'^// (FUNCTION|STUB): GAMEMD 0x([0-9A-Fa-f]+)\s*$')


def decomp_functions(root):
    """(address, file, line, name) of each decompiled function, by address."""
    out = []
    for dirpath, _, files in os.walk(root):
        for f in files:
            if not f.endswith(('.cpp', '.h', '.hpp')):
                continue
            path = os.path.join(dirpath, f)
            with open(path, errors='replace') as fh:
                lines = fh.readlines()
            for i, line in enumerate(lines):
                m = FUNC.match(line)
                if not m:
                    continue
                name = ''
                for nxt in lines[i + 1:i + 6]:
                    s = nxt.strip()
                    if s and not s.startswith('//'):
                        name = s.split('(')[0].split()[-1] if '(' in s else s
                        break
                out.append((int(m.group(2), 16), os.path.relpath(path, root), i + 1, name, m.group(1)))
    out.sort()
    return out


def ares_hooks(root):
    out = []
    for dirpath, _, files in os.walk(root):
        for f in files:
            if not f.endswith(('.cpp', '.h', '.hpp')):
                continue
            path = os.path.join(dirpath, f)
            with open(path, errors='replace') as fh:
                text = fh.read()
            for m in HOOK.finditer(text):
                line = text.count('\n', 0, m.start()) + 1
                rel = os.path.relpath(path, root)
                area = rel.split(os.sep)[1] if rel.startswith('Ext' + os.sep) else rel.split(os.sep)[0]
                out.append((int(m.group(2), 16), m.group(3) or '', m.group(1), rel, line, area))
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('ares_src')
    ap.add_argument('--decomp', default=os.path.join(os.path.dirname(__file__), '..', '..', 'vendor', 'ra2-decomp', 'src'))
    ap.add_argument('--csv')
    ap.add_argument('--max-span', type=lambda s: int(s, 0), default=0x4000,
                    help='a hook further than this past the nearest function start counts as unmapped')
    a = ap.parse_args()
    funcs = decomp_functions(a.decomp)
    starts = [f[0] for f in funcs]
    hooks = ares_hooks(a.ares_src)
    rows, by_area, by_func = [], collections.defaultdict(lambda: [0, 0]), collections.Counter()
    for addr, name, kind, rel, line, area in hooks:
        i = bisect.bisect_right(starts, addr) - 1
        f = funcs[i] if i >= 0 and addr - funcs[i][0] <= a.max_span else None
        # The next function start bounds this one: a hook past it is in code the decomp does not have.
        if f and i + 1 < len(funcs) and addr >= funcs[i + 1][0]:
            f = None
        rows.append((f'{addr:08X}', name, kind, rel, line, area,
                     f'{f[0]:08X}' if f else '', f[3] if f else '', f'{f[1]}:{f[2]}' if f else '',
                     f'+0x{addr - f[0]:X}' if f else '', f[4] if f else ''))
        by_area[area][0] += 1
        if f:
            by_area[area][1] += 1
            by_func[f[0]] += 1
    mapped = sum(1 for r in rows if r[6])
    stubs = sum(1 for r in rows if r[10] == 'STUB')
    print(f'decompiled functions: {len(funcs)}')
    print(f'Ares hooks: {len(hooks)}; inside a decompiled function: {mapped} ({100 * mapped // max(1, len(hooks))}%), '
          f'of them in a stub: {stubs}; distinct functions touched: {len(by_func)}')
    print('by area (hooks, mapped):')
    for area, (n, m) in sorted(by_area.items(), key=lambda kv: -kv[1][0]):
        print(f'  {area:24} {n:5} {m:5}')
    if a.csv:
        with open(a.csv, 'w', newline='') as fh:
            w = csv.writer(fh)
            w.writerow(['address', 'hook', 'kind', 'ares_file', 'ares_line', 'area', 'function_address', 'function', 'decomp_at', 'offset', 'decomp_kind'])
            w.writerows(sorted(rows))
        print(f'wrote {a.csv}')


if __name__ == '__main__':
    sys.exit(main())

#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-4-Clause
"""Lists the INI keys the Ares documentation describes, and whether the port reads them.

    doc_keys.py list <Ares-docs checkout> [out.csv]     section,key,default,page (tests/keymod/doc_keys.csv)
    doc_keys.py status <doc_keys.csv> [src dir] [results.csv]
                                                        adds read=yes|composed|no (the key as a literal in
                                                        src/*.cpp, or its parts as literals) and test= the
                                                        key test's case and result (tests/run_keymod.py)

The documentation is https://ares-developers.github.io/Ares-docs/ (Ares-Developers/Ares-docs). Only key
names, defaults and page links are kept: read the page for what a key does.
"""
import csv, glob, os, re, sys

BASE = 'https://ares-developers.github.io/Ares-docs/'
COLON = re.compile(r'^\s*:\[([^\]]+)\]\s*([A-Za-z0-9_.%#\[\]-]+?)=')
PIPE = re.compile(r'^\s*``\[([^\]]+)\]``\s*\|>\|\s*``([A-Za-z0-9_.%#-]+?)=')
DEFAULT = re.compile(r'[Dd]efaults? (?:is |to |value is )?[`]{1,2}([^`]+)[`]{1,2}')


def entries(path):
    lines = open(path, encoding='utf-8', errors='replace').read().split('\n')
    i = 0
    while i < len(lines):
        m = COLON.match(lines[i]) or PIPE.match(lines[i])
        if not m:
            i += 1
            continue
        # the entry: this line and the indented lines that follow it
        body = [lines[i]]
        j = i + 1
        while j < len(lines) and lines[j].strip() and (lines[j][0] in ' \t') and not COLON.match(lines[j]) \
                and not PIPE.match(lines[j]):
            body.append(lines[j])
            j += 1
        text = ' '.join(s.strip() for s in body)
        d = DEFAULT.search(text)
        yield m.group(1), m.group(2), d.group(1).strip() if d else ''
        i = j


def page_of(root, path):
    rel = os.path.relpath(path, root)
    return BASE + rel[:-4] + '.html'


def cmd_list(root, out):
    rows, seen = [], set()
    for path in sorted(glob.glob(os.path.join(root, '**', '*.rst'), recursive=True)):
        for section, key, default in entries(path):
            k = (section.lower(), key.lower())
            if k in seen:
                continue
            seen.add(k)
            rows.append((section, key, default, page_of(root, path)))
    w = csv.writer(open(out, 'w', newline='') if out else sys.stdout)
    w.writerow(['section', 'key', 'default', 'page'])
    w.writerows(rows)
    if out:
        print('%d keys -> %s' % (len(rows), out))


def cmd_status(csvpath, src, results=None):
    text = ''
    for p in glob.glob(os.path.join(src, '*.cpp')) + glob.glob(os.path.join(src, '*.h')):
        text += open(p, encoding='utf-8', errors='replace').read()
    lits = set(re.findall(r'"([^"\n]*)"', text))
    low = {s.lower() for s in lits}
    tested = {}
    if results and os.path.exists(results):
        for r in csv.DictReader(open(results)):
            tested[r['key'].lower()] = '%s %s' % (r['case'], r['result'])
    rd = csv.DictReader(open(csvpath))
    w = csv.writer(sys.stdout)
    w.writerow(['section', 'key', 'default', 'page', 'read', 'test'])
    for r in rd:
        key = r['key']
        state = 'no'
        if key.lower() in low:
            state = 'yes'
        elif '.' in key:
            parts = key.split('.')
            for n in range(1, len(parts)):
                pre, suf = '.'.join(parts[:n]), '.'.join(parts[n:])
                if any(s.startswith(pre.lower()) for s in low) and (suf.lower() in low or ('.' + suf).lower() in low
                                                                      or ('%s' + suf).lower() in low):
                    state = 'composed'
                    break
        w.writerow([r['section'], key, r['default'], r['page'], state, tested.get(key.lower(), '')])


if __name__ == '__main__':
    a = sys.argv[1:]
    if len(a) >= 2 and a[0] == 'list':
        cmd_list(a[1], a[2] if len(a) > 2 else None)
    elif len(a) >= 2 and a[0] == 'status':
        cmd_status(a[1], a[2] if len(a) > 2 else os.path.join(os.path.dirname(__file__), '..', 'src'),
                   a[3] if len(a) > 3 else None)
    else:
        print(__doc__)
        sys.exit(2)

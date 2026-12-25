#!/usr/bin/env python3
"""What the objects of a random map are worth, how often and how many there may be, out of VCMI's config (GPL-2.0-or-later):
  tools/spoils.py VCMI-DIR > src/heroes3/core/spoils.inc
SPDX-License-Identifier: GPL-2.0-or-later"""
import glob, json, os, re, sys

root = sys.argv[1] + '/config/objects/'
rows = {}
for path in sorted(glob.glob(root + '*.json')):
    text = open(path, encoding='utf-8').read()
    text = re.sub(r'("(?:\\.|[^"\\])*")|//[^\n]*|/\*.*?\*/', lambda m: m.group(1) or '', text, flags=re.S)
    text = re.sub(r',(\s*[}\]])', r'\1', text)
    for name, o in json.loads(text).items():
        if 'index' not in o:
            continue
        for sub, t in o.get('types', {}).items():
            r = dict(o.get('base', {}).get('rmg', {}))
            r.update(t.get('rmg', {}))
            if r.get('value') and r.get('rarity') and 'index' in t:
                rows[(o['index'], t['index'])] = (r['value'], r['rarity'], r.get('zoneLimit', 0), r.get('mapLimit', 0), name if name == sub else name + ' ' + sub)
print('/* made by tools/spoils.py from VCMI (GPL-2.0-or-later): class, sub, value, how often, at most in a zone and on the map (0: any) */')
for (i, s), (v, r, z, m, n) in sorted(rows.items()):
    print(f'{{ {i}, {s}, {v}, {r}, {z}, {m} }}, /* {n} */')

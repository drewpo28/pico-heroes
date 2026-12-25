#!/usr/bin/env python3
"""How the grounds meet: which picture of a ground a tile gets by what is around it, out of VCMI's config (GPL-2.0-or-later):
  tools/ground.py VCMI-DIR > src/heroes3/core/ground.inc
SPDX-License-Identifier: GPL-2.0-or-later"""
import json, re, sys

t = open(sys.argv[1] + '/config/terrainViewPatterns.json').read()
t = re.sub(r'("(?:\\.|[^"\\])*")|//[^\n]*', lambda m: m.group(1) or '', t)
views = json.loads(re.sub(r',(\s*[}\]])', r'\1', t))['terrainView']
ids = [v['id'] for v in views]
RULES = ['DIRT_', 'SAND_', 'EITHER', 'SAME', 'ANY']
print('/* made by tools/ground.py from VCMI (GPL-2.0-or-later). Rules: a kind, or AS + a pattern\'s number; and its points */')
print('enum { %s, AS };' % ', '.join(RULES))
print('const Pattern PATTERNS[] = {')
for v in views:
    cells = []
    for c in v['data']:
        rs = []
        for r in c.replace(' ', '').split(','):
            n, _, p = r.partition('-')
            rs.append('{ %s, %s }' % (dict(zip('DSTN?', RULES)).get(n) or 'AS + %d' % ids.index(n), p or 0))
        cells.append('{ %d, { %s } }' % (len(rs), ', '.join(rs)))
    looks = []
    for g in ('normal', 'dirt', 'sand', 'water', 'rock'):
        m = v['mapping'].get(g, '').replace(' ', '')
        turns, _, rest = m.rpartition(':')
        rs = [(r.split('-') * 2)[:2] if '-' not in r else r.split('-') for r in rest.split(',')] if m else []
        rs = (rs + [('0', '0'), ('0', '0')])[:2]
        looks.append('{ %d, %s, { %s } }' % (1 if len([r for r in rest.split(',') if r]) == 1 else 2 if m else 0, turns.rstrip('D') or 0, ', '.join('{ %s, %s }' % tuple(r) for r in rs)))
    print('    { %d, %s,\n      { %s },\n      { %s } }, /* %s */' % (v.get('minPoints', 0), 'true' if v.get('decoration') else 'false', ', '.join(looks), ', '.join(cells), v['id']))
print('};')

#!/usr/bin/env python3
"""Which of the original's sounds belong to what, from VCMI (GPL-2.0-or-later, github.com/vcmi/vcmi):
    tools/sounds.py CONFIG-DIR > src/heroes3/core/sounds.inc
SPDX-License-Identifier: GPL-2.0-or-later"""
import json
import os
import re
import sys


def load(name):
    t = open(os.path.join(sys.argv[1], name + '.json')).read()
    t = re.sub(r'("(?:\\.|[^"\\])*")|//[^\n]*|/\*.*?\*/', lambda m: m.group(1) or '', t, flags=re.S)
    return json.loads(re.sub(r',(\s*[}\]])', r'\1', t))


print("/* Made by tools/sounds.py out of VCMI's config files, GPL-2.0-or-later. Do not edit. */")

# a creature's are its four letters and one of these
ENDS = {'attack': 'ATTK', 'defend': 'DFND', 'killed': 'KILL', 'move': 'MOVE', 'shoot': 'SHOT', 'wince': 'WNCE', 'startMoving': 'EXT1', 'endMoving': 'EXT2'}
who, odd = {}, []
for f in 'castle rampart tower inferno necropolis dungeon stronghold fortress conflux neutral special'.split():
    for c in load('creatures/' + f).values():
        s = {k: v.upper().replace('.WAV', '') for k, v in (c.get('sound') or {}).items() if v}
        if c['index'] > 149:
            continue
        at = next((s[k][:4] for k in ENDS if k in s), '')
        who[c['index']] = (at, 'startMoving' in s)
        odd += [(c['index'], k, v) for k, v in s.items() if v != at + ENDS[k]]
print('const char CREATURE_SOUNDS[%d][5] = {' % (max(who) + 1))
row = ['"%s"' % who.get(i, ('', 0))[0] for i in range(max(who) + 1)]
for i in range(0, len(row), 16):
    print('    ' + ' '.join(r + ',' for r in row[i:i + 16]))
print('};')
print('const uint8_t RISES[] = { %s }; /* they have sounds for the start and the end of a way */' % ', '.join(str(i) for i in sorted(who) if who[i][1]))
print('struct OddSound\n{\n    uint8_t creature, what;\n    char name[10];\n};')
print('const OddSound ODD_SOUNDS[] = {')
for i, k, v in odd:
    print('    { %d, %s, "%s" },' % (i, 'SOUND_' + k.upper().replace('MOVING', ''), v))
print('};')

spells = {}
for f in 'adventure offensive other timed ability'.split():
    for s in load('spells/' + f).values():
        n = (s.get('sounds') or {}).get('cast')
        if n and s.get('index', 256) < 256:
            spells[s['index']] = n.upper()
print('const char SPELL_SOUNDS[%d][10] = {' % (max(spells) + 1))
row = ['"%s"' % spells.get(i, '') for i in range(max(spells) + 1)]
for i in range(0, len(row), 10):
    print('    ' + ' '.join(r + ',' for r in row[i:i + 10]))
print('};')

# places on the map: the sound around them, that of a visit, and whether they are picked up; by the class and the kind
rows = {}
for f in sorted(os.listdir(os.path.join(sys.argv[1], 'objects'))):
    for name, o in load('objects/' + f[:-5]).items():
        if 'index' not in o:
            continue
        def one(s):
            s = s or {}
            return [(s.get(k) or [''])[0].upper() for k in ('ambient', 'visit', 'removal')]
        base = one((o.get('base') or {}).get('sounds'))
        kinds = {}
        for t in (o.get('types') or {}).values():
            if not isinstance(t, dict) or 'index' not in t:
                continue
            k = [a or b for a, b in zip(one(t.get('sounds')), base)]
            if k != base:
                kinds[t['index']] = k
        if any(base):
            rows[o['index'], -1] = base
        for t, k in kinds.items():
            rows[o['index'], t] = k
print('struct PlaceSound\n{\n    int16_t what, kind; /* kind -1: all the others */\n    char around[10], visit[14];\n    uint8_t gone; /* 1 picked up, 2 killed */\n};')
print('const PlaceSound PLACE_SOUNDS[] = {')
for (c, t), (a, v, r) in sorted(rows.items(), key=lambda x: (x[0][0], -x[0][1])):
    print('    { %d, %d, "%s", "%s", %d },' % (c, t, a, v, 1 if r.startswith('PICK') else 2 if r else 0))
print('};')

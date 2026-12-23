#!/usr/bin/env python3
"""What a hero knows of magic at the start, from VCMI (GPL-2.0-or-later, github.com/vcmi/vcmi, config/heroes
and config/spells):
    tools/heroes.py CONFIG-DIR > src/core/heroes.inc
SPDX-License-Identifier: GPL-2.0-or-later"""
import json
import os
import re
import sys


def load(name):
    t = open(os.path.join(sys.argv[1], name + '.json')).read()
    t = re.sub(r'("(?:\\.|[^"\\])*")|//[^\n]*|/\*.*?\*/', lambda m: m.group(1) or '', t, flags=re.S)
    return json.loads(re.sub(r',(\s*[}\]])', r'\1', t))


spells = {}
for f in 'adventure offensive other timed'.split():
    spells.update({k: v['index'] for k, v in load('spells/' + f).items() if 'index' in v})
heroes = {}
for f in 'castle rampart tower inferno necropolis dungeon stronghold fortress conflux special'.split():
    for h in load('heroes/' + f).values():
        skills = {s['skill']: ['basic', 'advanced', 'expert'].index(s['level']) + 1 for s in h.get('skills', [])}
        book = h.get('spellbook')
        assert book is None or len(book) == 1
        heroes[h['index']] = (spells[book[0]] if book else 255,) + tuple(skills.get(s, 0) for s in 'wisdom earthMagic waterMagic fireMagic airMagic sorcery'.split())
print("/* Made by tools/heroes.py out of VCMI's config files, GPL-2.0-or-later. Do not edit. */")
print('const HeroFacts HEROES[156] = {')
for i in range(0, 156, 4):
    print('    ' + ' '.join('{ %d, %d, { %d, %d, %d, %d }, %d },' % heroes[k] for k in range(i, min(i + 4, 156))))
print('};')

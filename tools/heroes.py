#!/usr/bin/env python3
"""What a hero knows at the start: his spell and his secondary skills, and what he is a master of, from VCMI (GPL-2.0-or-later, github.com/vcmi/vcmi, config/heroes,
config/creatures and config/spells):
    tools/heroes.py CONFIG-DIR > src/heroes3/core/heroes.inc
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
SKILLS = ('pathfinding archery logistics scouting diplomacy navigation leadership wisdom mysticism luck ballistics eagleEye necromancy estates '
          'fireMagic airMagic waterMagic earthMagic scholar tactics artillery learning offence armorer intelligence sorcery resistance firstAid').split()
RESOURCES = 'wood mercury ore sulfur crystal gems gold'.split()
beasts = {}
for f in 'castle rampart tower inferno necropolis dungeon stronghold fortress conflux neutral special'.split():
    beasts.update({k: v for k, v in load('creatures/' + f).items() if 'index' in v})


def family(name):  # it and what it becomes
    more = beasts[name].get('upgrades', [])
    return [beasts[name]['index'], beasts[more[0]]['index'] if more else beasts[name]['index']]


def craft(name, s):  # kind, of whom or what, and the numbers of those that have fixed ones: attack, defense, damage, speed
    if 'secondary' in s:
        return ['CRAFT_SKILL', SKILLS.index(s['secondary']), 0, 0, 0, 0, 0]
    if 'creature' in s:
        return ['CRAFT_BEAST'] + family(s['creature']) + [0, 0, 0, s['creature'] != 'ballista']
    if name == 'dracon':
        return ['CRAFT_BETTER', beasts['enchanter']['index'], 0, 0, 0, 0, 0]
    if name == 'gelu':
        return ['CRAFT_BETTER', beasts['sharpshooter']['index'], 0, 0, 0, 0, 0]
    fixed, who = [0, 0, 0, 0], None
    for b in s.get('bonuses', {}).values():
        b = dict(s.get('base', {}), **b)
        t, sub = b['type'], b.get('subtype', '')
        if t == 'GENERATE_RESOURCE':
            return ['CRAFT_WEALTH', RESOURCES.index(sub[9:]), 0, 0, 0, 0, 0]
        if t == 'GENERAL_DAMAGE_PREMY':
            return ['CRAFT_SPELL', spells['bless'], 0, 0, 0, 0, 0]
        if t == 'STACKS_SPEED' and not b.get('limiters'):
            return ['CRAFT_SPEED', 0, 0, 0, 0, 0, b['val']]
        if 'SPELL' in t or 'ENCHANT' in t:
            return ['CRAFT_SPELL', spells[sub[6:].replace('Trigger', '')], 0, 0, 0, 0, 0]
        who = b['limiters'][0].get('creature')
        fixed[{'PRIMARY_SKILL': 'defence' in sub, 'CREATURE_DAMAGE': 2, 'STACKS_SPEED': 3}[t]] = b['val']
    if fixed == [0, 0, 0, 0]:
        return ['CRAFT_NONE', 0, 0, 0, 0, 0, 0]
    return (['CRAFT_FIXED'] + family(who) if who else ['CRAFT_DRAGONS', 0, 0]) + fixed


heroes = {}
for f in 'castle rampart tower inferno necropolis dungeon stronghold fortress conflux special'.split():
    for name, h in load('heroes/' + f).items():
        skills = [(SKILLS.index(s['skill']), ['basic', 'advanced', 'expert'].index(s['level']) + 1) for s in h.get('skills', [])]
        assert len(skills) < 3
        skills += [(0, 0)] * (2 - len(skills))
        book = h.get('spellbook')
        assert book is None or len(book) == 1
        heroes[h['index']] = (spells[book[0]] if book else 255,) + skills[0] + skills[1] + tuple(craft(name, h['specialty']))
print("/* Made by tools/heroes.py out of VCMI's config files, GPL-2.0-or-later. Do not edit. */")
print('const HeroFacts HEROES[156] = {')
for i in range(0, 156, 2):
    print('    ' + ' '.join('{ %d, { { %d, %d }, { %d, %d } }, %s, { %d, %d }, %d, %d, %d, %d },' % heroes[k] for k in range(i, i + 2)))
print('};')

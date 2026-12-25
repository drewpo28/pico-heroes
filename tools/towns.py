#!/usr/bin/env python3
"""What VCMI (GPL-2.0-or-later, github.com/vcmi/vcmi, config/factions and config/creatures) knows
of the towns, as tables for src/heroes3/core/town.cpp and world.cpp:
    tools/towns.py DIR > src/heroes3/core/towns.inc
DIR has castle.json ... conflux.json of factions and cr/castle.json ... of creatures.
SPDX-License-Identifier: GPL-2.0-or-later"""
import json
import os
import re
import sys

TOWNS = 'castle rampart tower inferno necropolis dungeon stronghold fortress conflux'.split()
CREATURES = TOWNS + ['neutral', 'special']
IDS = {n: i for i, n in enumerate(
    'mageGuild1 mageGuild2 mageGuild3 mageGuild4 mageGuild5 tavern shipyard fort citadel castle villageHall townHall '
    'cityHall capitol marketplace resourceSilo blacksmith special1 horde1 horde1Upgr ship special2 special3 special4 '
    'horde2 horde2Upgr grail extraTownHall extraCityHall extraCapitol'.split())}
for i in range(7):
    IDS['dwellingLvl%d' % (i + 1)] = 30 + i
    IDS['dwellingUpLvl%d' % (i + 1)] = 37 + i
# what the library of buildings says for all towns
AFTER = {'mageGuild2': 'mageGuild1', 'mageGuild3': 'mageGuild2', 'mageGuild4': 'mageGuild3', 'mageGuild5': 'mageGuild4',
         'citadel': 'fort', 'castle': 'citadel', 'townHall': 'villageHall', 'cityHall': 'townHall', 'capitol': 'cityHall'}
NEEDS = {'townHall': ['tavern'], 'cityHall': ['mageGuild1', 'marketplace', 'blacksmith'], 'capitol': ['castle'],
         'resourceSilo': ['marketplace'], 'ship': ['shipyard']}
# the bits of a town's own list in H3M maps
SPECIAL = {'castle': (18, 20, 19), 'rampart': (18, 19, 20), 'tower': (10, 20, 18, 19), 'inferno': (0, 18, 19, 20),
           'necropolis': (18, 19, 20), 'dungeon': (10, 18, 19, 20), 'stronghold': (18, 19, 20, 21), 'fortress': (20, 19, 18),
           'conflux': (10, 18)}
RESOURCES = {'mercury': 1, 'sulfur': 3, 'crystal': 4, 'gems': 5}
LETTERS = ('cs', 'rm', 'tw', 'in', 'nc', 'dg', 'st', 'fr', 'fr')


def load(name):
    t = open(os.path.join(sys.argv[1], name + '.json')).read()
    t = re.sub(r'("(?:\\.|[^"\\])*")|//[^\n]*|/\*.*?\*/', lambda m: m.group(1) or '', t, flags=re.S)
    return json.loads(re.sub(r',(\s*[}\]])', r'\1', t))


def flat(r):
    """["x"] or ["allOf", ["x"], ["y"]]"""
    if not r:
        return []
    if r[0] == 'allOf':
        return [x for q in r[1:] for x in flat(q)]
    assert len(r) == 1 and r[0] in IDS, r
    return [r[0]]


base = lambda f: f.rsplit('.', 1)[0].lower()
creatures = {}
number = {}
for f in CREATURES:
    for name, c in load('cr/' + f).items():
        if 'index' in c and 'graphics' in c and 'animation' in c['graphics']:
            creatures[c['index']] = base(c['graphics']['animation'])
            number[name] = c['index']

out = []
places = []
for t, name in enumerate(TOWNS):
    d = load(name)
    d = d.get(name, d)
    town = d['town']
    mine = []
    for k, s in town['structures'].items():
        if s:
            mine.append((s.get('z', 0), len(mine), base(s['animation']), s['x'], s['y'], IDS.get(k, 255), base(s.get('border') or '.')))
    mine.sort()
    first = len(places)
    places += ['{ "%s", %d, %d, %d, "%s" }' % (f, x, y, i, e) for _, _, f, x, y, i, e in mine]
    after, needs, there = [255] * 44, [0] * 44, 0
    for k, b in town['buildings'].items():
        if b is None and k in ('horde2', 'horde2Upgr', 'mageGuild4', 'mageGuild5', 'ship', 'shipyard', 'special1', 'special2', 'special3', 'special4') \
                and k not in town['structures']:
            continue
        b = b or {}
        up = b.get('upgrades') or AFTER.get(k)
        if up:
            after[IDS[k]] = IDS[up]
            needs[IDS[k]] |= 1 << IDS[up]
        for r in flat(b.get('requires')) + NEEDS.get(k, []):
            needs[IDS[k]] |= 1 << IDS[r]
        there |= 1 << IDS[k]
    slots = [[[255] * 5 for _ in range(4)] for _ in range(5)]
    for r, row in enumerate(town['hallSlots']):
        for c, cell in enumerate(row):
            for i, k in enumerate(cell):
                slots[r][c][i] = IDS[k]
    sp = (list(SPECIAL[name]) + [0] * 4)[:4]
    horde = [h if h >= 0 else 255 for h in (town['horde'] + [-1, -1])[:2]]
    arr = lambda v: '{ ' + ', '.join(str(x) for x in v) + ' }'
    out.append('    { "%s", "tpthbk%s", "%s", "%s", %d, %d, %s, %s, %d, %d, 0x%XULL,\n      %s,\n      { %s },\n      { %s },\n      { %s } },' % (
        base(town['townBackground']), LETTERS[t], base(town['buildingsIcons']), base(d['creatureBackground']['130px']), first, len(places) - first,
        arr(sp), arr(horde), town['mageGuild'], RESOURCES.get(town.get('primaryResource'), 0), there,
        arr(after), ', '.join('0x%XULL' % n if n else '0' for n in needs),
        ', '.join('{ ' + ', '.join(arr(c) for c in r) + ' }' for r in slots),
        ', '.join(arr([number[c] for c in lv[:2]]) for lv in town['creatures'])))

print('/* Made by tools/towns.py out of VCMI\'s config files, GPL-2.0-or-later. Do not edit. */')
print('const TownPlace PLACES[] = {')
print(''.join('    %s,\n' % p for p in places) + '};')
print('const TownFacts TOWNS[] = {\n' + '\n'.join(out) + '\n};')
most = max(creatures) + 1
print('const char CREATURE_DEF[][9] = {')
print(''.join('    "%s",\n' % creatures.get(i, '') for i in range(most)) + '};')

#!/usr/bin/env python3
"""Where the walls of the nine towns stand on the battlefield, from VCMI (GPL-2.0-or-later, github.com/vcmi/vcmi,
config/factions with config/spells/moats.json beside them, config/creatures):
    tools/siege.py CONFIG-DIR > src/heroes3/core/siege.inc
SPDX-License-Identifier: GPL-2.0-or-later"""
import json
import os
import re
import sys


def load(name):
    t = open(os.path.join(sys.argv[1], name + '.json')).read()
    t = re.sub(r'("(?:\\.|[^"\\])*")|//[^\n]*|/\*.*?\*/', lambda m: m.group(1) or '', t, flags=re.S)
    return json.loads(re.sub(r',(\s*[}\]])', r'\1', t))


TOWNS = 'castle rampart tower inferno necropolis dungeon stronghold fortress conflux'.split()
number = {}
for f in TOWNS + ['neutral']:
    for name, c in load('creatures/' + f).items():
        number[name] = c['index']
moats = load('factions/moats')
print("/* Made by tools/siege.py out of VCMI's config files, GPL-2.0-or-later. Do not edit. */")
print('const SiegeFacts SIEGES[TOWN_TYPES] = {')
for f in TOWNS:
    town = next(iter(load('factions/' + f).values()))['town']
    s = town['siege']
    moat = moats[town['moatAbility']]['levels']['base']['battleEffects']['moat']
    hexes = [h for part in moat['moatHexes'] for h in part]
    mines = len(moat['moatHexes']) > 1
    w, t, still, gate = s['walls'], s['towers'], s['static'], s['gate']
    at = [w['upper'], w['upperMid'], w['bottomMid'], w['bottom'], gate['gate'], t['top']['tower'], t['bottom']['tower'], t['keep']['tower'],
          still['background'], still['top'], still['bottom'], gate['arch'], s['moat'].get('moat'), s['moat'].get('bank'),
          t['top']['battlement'], t['bottom']['battlement'], t['keep']['battlement'],
          t['top']['creature'], t['bottom']['creature'], t['keep']['creature']]
    print('    { "%s", %d, %d, %d, %d,\n      { %s } },' % (s['imagePrefix'][2:].lower(), number[s['shooter']], moat['moatDamage'], mines, 94 in hexes,
                                                          ', '.join('{ %d, %d }' % (p['x'], p['y']) if p else '{ -1, -1 }' for p in at)))
print('};')

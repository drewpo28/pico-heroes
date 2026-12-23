#!/usr/bin/env python3
"""What creatures do in battles beside their numbers, and what stands on the battlefields, from VCMI (GPL-2.0-or-later,
github.com/vcmi/vcmi, config/creatures and config/obstacles.json):
    tools/battle.py CONFIG-DIR > src/core/battle.inc
SPDX-License-Identifier: GPL-2.0-or-later"""
import json
import os
import re
import sys


def load(name):
    t = open(os.path.join(sys.argv[1], name + '.json')).read()
    t = re.sub(r'("(?:\\.|[^"\\])*")|//[^\n]*|/\*.*?\*/', lambda m: m.group(1) or '', t, flags=re.S)
    return json.loads(re.sub(r',(\s*[}\]])', r'\1', t))


BY = {'SHOOTER': 'SHOOTS', 'FLYING': 'FLIES', 'NO_MELEE_PENALTY': 'GOOD_HANDS', 'NO_DISTANCE_PENALTY': 'FAR_SHOT', 'BLOCKS_RETALIATION': 'NO_ANSWER',
      'UNLIMITED_RETALIATIONS': 'ANSWERS_ALL', 'JOUSTING': 'JOUSTS', 'CHARGE_IMMUNITY': 'STANDS_CHARGE', 'ATTACKS_ALL_ADJACENT': 'ALL_AROUND',
      'TWO_HEX_ATTACK_BREATH': 'BREATH', 'THREE_HEADED_ATTACK': 'THREE_HEADS', 'RETURN_AFTER_STRIKE': 'RETURNS', 'HP_REGENERATION': 'REGENERATES',
      'DOUBLE_DAMAGE_CHANCE': 'DEATH_BLOW', 'UNDEAD': 'UNDEAD', 'NON_LIVING': 'LIFELESS', 'GARGOYLE': 'LIFELESS'}
facts, missiles = {}, []
for f in 'castle rampart tower inferno necropolis dungeon stronghold fortress conflux neutral'.split():
    for c in load('creatures/' + f).values():
        does, morale, luck, cut = set(), 0, 0, 0
        for b in (c.get('abilities') or {}).values():
            if not b:
                continue
            t, sub = b.get('type'), str(b.get('subtype', ''))
            if t in BY:
                does.add(BY[t])
            if t == 'ADDITIONAL_ATTACK':
                does.add('TWICE')
            if t == 'ADDITIONAL_RETALIATION':
                does.add('ANSWERS_TWICE')
            if t == 'SPELL_LIKE_ATTACK':
                does.add('CLOUD')
            if sub == 'lifeDrain':
                does.add('DRAINS')
            if sub == 'deathStare':
                does.add('STARES')
            if t == 'ENEMY_DEFENCE_REDUCTION':
                cut = b['val']
            if t == 'MORALE':
                morale = b['val']
            if t == 'LUCK':
                luck = b['val']
        if c.get('doubleWide'):
            does.add('WIDE')
        m = (c.get('graphics') or {}).get('missile') or {}
        shot = 255
        if m.get('projectile') and 'SHOOTS' in does:
            d = m['projectile'].lower().replace('.def', '')
            if d not in missiles:
                missiles.append(d)
            shot = missiles.index(d)
        if c['index'] < 145:
            facts[c['index']] = (' | '.join(sorted(does)) or '0', morale, luck, cut, shot)
print("/* Made by tools/battle.py out of VCMI's config files, GPL-2.0-or-later. Do not edit. */")
print('const char MISSILES[][9] = { %s };' % ', '.join('"%s"' % m for m in missiles))
print('const Nature NATURES[145] = {')
for i in range(145):
    print('    { %s, %d, %d, %d, %d },' % facts.get(i, ('0', 0, 0, 0, 255)))
print('};')

GROUND = ['dirt', 'sand', 'grass', 'snow', 'swamp', 'rough', 'subterra', 'lava']
rows, blocked = [], []
for k, o in load('obstacles').items():
    where = sum(1 << GROUND.index(t) for t in o.get('allowedTerrains') or [] if t in GROUND)
    if 'sand_shore' in (o.get('specialBattlefields') or []):
        where |= 1 << 8
    if 'ship' in (o.get('specialBattlefields') or []):
        where |= 1 << 9
    if not where:
        continue
    rows.append('{ "%s", 0x%03x, %d, %d, %d, %d, %d, %d }' % (o['animation'].lower()[:-4], where, o['absolute'], bool(o.get('foreground')), o['width'], o['height'],
                                                              len(blocked), len(o['blockedTiles'])))
    blocked += o['blockedTiles']
print('const Obstacle OBSTACLES[] = {')
for r in rows:
    print('    %s,' % r)
print('};')
print('const int OBSTACLE_KINDS = %d;' % len(rows))
print('const int16_t OBSTACLE_TILES[] = {')
for i in range(0, len(blocked), 24):
    print('    ' + ' '.join('%d,' % b for b in blocked[i:i + 24]))
print('};')

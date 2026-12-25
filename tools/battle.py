#!/usr/bin/env python3
"""What creatures do in battles beside their numbers, and what stands on the battlefields, from VCMI (GPL-2.0-or-later,
github.com/vcmi/vcmi, config/creatures and config/obstacles.json):
    tools/battle.py CONFIG-DIR > src/heroes3/core/battle.inc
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
      'DOUBLE_DAMAGE_CHANCE': 'DEATH_BLOW', 'NO_WALL_PENALTY': 'OVER_WALLS', 'CATAPULT': 'BREAKS', 'CATAPULT_EXTRA_SHOTS': 'BREAKS_MORE', 'UNDEAD': 'UNDEAD', 'NON_LIVING': 'LIFELESS', 'GARGOYLE': 'LIFELESS', 'SIEGE_WEAPON': 'LIFELESS'}
# against magic: what it cannot be touched by, and what hurts it twice (fight.h knows which spells)
WARD = {('MIND_IMMUNITY', ''): 'NO_MIND', ('SPELL_SCHOOL_IMMUNITY', 'fire'): 'NO_FIRE', ('SPELL_IMMUNITY', 'blind'): 'NO_BLIND',
        ('SPELL_IMMUNITY', 'iceBolt'): 'OF_WATER', ('SPELL_IMMUNITY', 'meteorShower'): 'OF_AIR', ('SPELL_IMMUNITY', 'lightningBolt'): 'OF_EARTH',
        ('MORE_DAMAGE_FROM_SPELL', 'iceBolt'): 'OF_FIRE', ('SPELL_RESISTANCE_AURA', ''): 'AURA', ('MAGIC_MIRROR', ''): 'MIRROR',
        ('CHANGES_SPELL_COST_FOR_ALLY', ''): 'CHEAPER', ('CHANGES_SPELL_COST_FOR_ENEMY', ''): 'DEARER'}
facts, missiles = {}, []
for f in 'castle rampart tower inferno necropolis dungeon stronghold fortress conflux neutral special'.split():
    for c in load('creatures/' + f).values():
        does, morale, luck, cut = set(), 0, 0, 0
        ward, king, above, resist, less = set(), 0, 0, 0, 0
        for b in (c.get('abilities') or {}).values():
            if not b:
                continue
            t, sub = b.get('type'), str(b.get('subtype', ''))
            if (t, sub) in WARD:
                ward.add(WARD[t, sub])
            if t == 'KING':
                king = b['val'] + 1
            if t == 'LEVEL_SPELL_IMMUNITY':
                above = b['val']
            if t == 'MAGIC_RESISTANCE':
                resist = b['val']
            if t == 'SPELL_DAMAGE_REDUCTION':
                less = b['val']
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
        if c['index'] < 149: # the last four are the war machines
            facts[c['index']] = (' | '.join(sorted(does)) or '0', morale, luck, cut, shot,
                                 max(1, min(c.get('level', 1), 7)), king, above, resist, less, ' | '.join(sorted(ward)) or '0')
print("/* Made by tools/battle.py out of VCMI's config files, GPL-2.0-or-later. Do not edit. */")
print('const char MISSILES[][9] = { %s };' % ', '.join('"%s"' % m for m in missiles))
print('const Nature NATURES[149] = {')
for i in range(149):
    print('    { %s, %d, %d, %d, %d, %d, %d, %d, %d, %d, %s },' % facts.get(i, ('0', 0, 0, 0, 255, 1, 0, 0, 0, 0, '0')))
print('};')

GROUND = ['dirt', 'sand', 'grass', 'snow', 'swamp', 'rough', 'subterra', 'lava']
FIELD = ['sand_shore', 'ship', 'cursed_ground', 'magic_plains', 'holy_ground', 'evil_fog', 'clover_field', 'lucid_pools', 'fiery_fields', 'rocklands', 'magic_clouds'] # enum Field
rows, blocked = [], []
for k, o in load('obstacles').items():
    where = sum(1 << GROUND.index(t) for t in o.get('allowedTerrains') or [] if t in GROUND)
    where |= sum(1 << 8 + FIELD.index(t) for t in o.get('specialBattlefields') or [])
    if not where:
        continue
    rows.append('{ "%s", 0x%05x, %d, %d, %d, %d, %d, %d }' % (o['animation'].lower()[:-4], where, o['absolute'], bool(o.get('foreground')), o['width'], o['height'],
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

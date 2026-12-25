#!/usr/bin/env python3
"""What the artifacts give and what the combined ones are made of, from VCMI (GPL-2.0-or-later, github.com/vcmi/vcmi):
    tools/arts.py CONFIG-DIR > src/heroes3/core/arts.inc
Where they are worn, their price and class are read from the game's own artraits.txt.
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
SKILLS = ['attack', 'defence', 'spellpower', 'knowledge']
RESOURCES = 'wood mercury ore sulfur crystal gems gold'.split()
SCHOOLS = {'earth': 1, 'water': 2, 'fire': 4, 'air': 8}
SIMPLE = {'MORALE': 'MORALE', 'LUCK': 'GOOD_LUCK', 'SIGHT_RADIUS': 'SIGHT', 'UNDEAD_RAISE_PERCENTAGE': 'RAISING', 'MAGIC_RESISTANCE': 'RESISTING', 'PERCENTAGE_DAMAGE_BOOST': 'SHOOTING',
          'LEARN_BATTLE_SPELL_CHANCE': 'EAVESDROPPING', 'SURRENDER_DISCOUNT': 'SURRENDERING', 'STACKS_SPEED': 'SPEED', 'MANA_REGENERATION': 'MANA',
          'MANA_PERCENTAGE_REGENERATION': 'ALL_MANA', 'SPELL_DURATION': 'LASTING', 'HP_REGENERATION': 'HEALING', 'CREATURE_GROWTH_PERCENT': 'GROWTH_PART',
          'LEVEL_SPELL_IMMUNITY': 'WARD'}
FLAGS = {'FLYING_MOVEMENT': 'FLYING', 'WATER_WALKING': 'WATER_WALKING', 'NO_DISTANCE_PENALTY': 'FAR_SHOTS', 'NO_WALL_PENALTY': 'WALL_SHOTS', 'FREE_SHOOTING': 'ENDLESS_SHOTS',
         'WHIRLPOOL_PROTECTION': 'SAFE_WHIRLS', 'FREE_SHIP_BOARDING': 'QUICK_BOARDING', 'BATTLE_NO_FLEEING': 'NO_RETREAT', 'BLOCK_ALL_MAGIC': 'NO_MAGIC', 'NONEVIL_ALIGNMENT_MIX': 'GOOD_COMPANY',
         'IMPROVED_NECROMANCY': 'BETTER_DEAD', 'MIND_IMMUNITY': None}
arts = {v['index']: (k, v) for k, v in load('artifacts').items() if 'index' in v}
number = {k: i for i, (k, v) in arts.items()}


def effects(art):
    b = arts[art][1].get('bonuses') or arts[art][1].get('instanceBonuses') or {}
    out = []
    for x in (b.values() if isinstance(b, dict) else b):
        t, val, sub = x['type'], x.get('val', 0), str(x.get('subtype', '')).split('.')[-1]
        if t == 'PRIMARY_SKILL' and x.get('limiters'):
            if sub == 'attack':
                out.append(('DRAGONS', 0, val))
        elif t == 'PRIMARY_SKILL':
            out.append(('SKILL', SKILLS.index(sub), val))
        elif t in ('MORALE', 'LUCK') and x.get('propagator'):
            out.append(('NO_' + t, 0, 1))
        elif t == 'STACK_HEALTH':
            out.append(('LIFE_PART' if x['valueType'] == 'PERCENT_TO_BASE' else 'LIFE', 0, val))
        elif t == 'MOVEMENT':
            out.append(('LAND' if sub.endswith('Land') else 'SEA', 0, val))
        elif t == 'SPELL_DAMAGE':
            out.append(('HARM', SCHOOLS[sub], val))
        elif t == 'BLOCK_MAGIC_ABOVE':
            out.append(('CEILING', 0, val))
        elif t == 'SPELLS_OF_SCHOOL':
            out.append(('SCHOOL_OF', SCHOOLS[sub], 1))
        elif t == 'SPELLS_OF_LEVEL':
            out.append(('LEVEL_OF', int(sub[-1]), 1))
        elif t == 'SPELL':
            out.append(('SPELL', spells[sub], val))
        elif t == 'SPELL_IMMUNITY':
            if sub in spells:
                out.append(('IMMUNE', spells[sub], 1))
        elif t == 'NEGATE_ALL_NATURAL_IMMUNITIES':
            if ('BARE', 0, 1) not in out:
                out.append(('BARE', 0, 1))
        elif t == 'SPELL_RESISTANCE_AURA' or (t == 'MAGIC_RESISTANCE' and x.get('propagator')):
            pass
        elif t == 'GENERATE_RESOURCE':
            out.append(('INCOME', RESOURCES.index(sub), val))
        elif t == 'CREATURE_GROWTH':
            out.append(('GROWTH', int(sub[-1]) - 1, val))
        elif t == 'OPENING_BATTLE_SPELL':
            out.append(('OPENING', spells[sub], val))
        elif t in SIMPLE:
            out.append((SIMPLE[t], 0, val))
        elif t in FLAGS:
            if FLAGS[t] and (FLAGS[t], 0, 1) not in out:
                out.append((FLAGS[t], 0, 1))
        else:
            raise SystemExit('what is ' + t)
    return out


N = 141
print("/* Made by tools/arts.py out of VCMI's config files, GPL-2.0-or-later. Do not edit. */")
print('const ArtGift GIFTS[] = {')
first, n = [], 0
sets = {}
for i in range(N):
    e = effects(i)
    parts = [number[p] for p in arts[i][1].get('components', [])]
    if parts:
        sets[i] = parts
        for p in parts:
            e += effects(p)
    first.append(n)
    n += len(e)
    if e:
        print('    ' + ' '.join('{ %s, %d, %d },' % x for x in e) + ' /* %d %s */' % (i, arts[i][0]))
first.append(n)
print('};\nconst uint16_t GIFT_FIRST[%d] = {' % len(first))
for i in range(0, len(first), 24):
    print('    ' + ', '.join(map(str, first[i:i + 24])) + ',')
print('};\nconst ArtSet SETS[] = {')
for i, p in sets.items():
    print('    { %d, %d, { %s } }, /* %s */' % (i, len(p), ', '.join(map(str, p)), arts[i][0]))
print('};')
print('const uint8_t ON_WATER[] = { %s };' % ', '.join(str(i) for i in range(N) if arts[i][1].get('onlyOnWaterMap') and i not in sets))

#!/usr/bin/env python3
"""Writes the tables of SPO/OGE and the keys of the disk from dskmap.json.

usage: tables.py

It writes gfx/pictures.json, for tools/pack.py and tools/masks.py, and
src/chase/pieces.h, for src/chase/key.c. The memory plan is REGIONS and GROUPS
below.
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TOP = os.path.dirname(os.path.dirname(HERE))

KINDS = ('bitmap', 'font', 'panel-bitmap', 'screen')
STAGES = [f'stage{n}' for n in range(1, 6)]
COMMON = ('panel', 'fonts', 'briefing', 'faces', 'scenery', 'effects', 'player', 'fades')
# Groups with a palette of their own. The others share palettes.
OWN_PALETTE = ('title', 'briefing', 'ending')

# Blocks of the original's memory: name, bank, first address as loaded, length,
# first page, how far the original's start-up code moved them, and the first
# address when the game runs.
REGIONS = [
    ('common', 0, 0x76F0, 0x7AF0, 48, 0x0E10, 0x76F0),
    ('stage1', 1, 0xC000, 0x1AF0, 52, 0, 0x5C00),
    ('stage2', 1, 0xE000, 0x1AF0, 52, -0x0500, 0x5C00),
    ('stage3', 6, 0xC000, 0x1AF0, 52, 0, 0x5C00),
    ('stage4', 6, 0xE000, 0x1AF0, 52, -0x0500, 0x5C00),
    ('stage5', 7, 0xC000, 0x1AF0, 52, 0, 0x5C00),
    ('title', 3, 0xC000, 0x4000, 53, 0, 0xC000),
    ('ending', 7, 0xE000, 0x1AF0, 55, -0x0500, 0x5C00),
    ('speech', 4, 0xC000, 0x4000, 56, 0, 0xC000),
]
# Pictures: the group of the loader, the groups of the map, first page, pages.
GROUPS = [
    ('common', COMMON, 58, 7),
    *((s, (s,), 65, 4) for s in STAGES),
    ('title', ('title',), 69, 7),
    ('ending', ('ending',), 69, 7),
    ('speech', (), 58, 0),
]
# The palette files, their first index and how many they have.
SETS = [('common', 0, 128), *((s, 128, 96) for s in STAGES), *((g, 0, 256) for g in OWN_PALETTE)]


def pieces_of(extents, bank, first, length, moved):
    """Where a block of memory is in the DSK file: offset, length, key."""
    found, at, end = [], first + moved, first + moved + length
    parts = sorted((int(e['address'], 16), e['length'], e['offset'], e['xor']) for e in extents if e['bank'] == bank)
    for a, n, offset, key in parts:
        if a + n <= at or a >= end:
            continue
        if a > at:
            sys.exit(f'nothing is loaded at {bank}:{at:04X}')
        n = min(a + n, end) - at
        offset += at - a
        if found and found[-1][0] + found[-1][1] == offset and found[-1][2] == key:
            found[-1][1] += n
        else:
            found.append([offset, n, key])
        at += n
    if at != end:
        sys.exit(f'nothing is loaded at {bank}:{at:04X}')
    return found


def piece_at(pieces, at, length):
    """The part of a block's pieces from `at` on, for the check of the map."""
    out = []
    for offset, n, key in pieces:
        if at < n and length:
            take = min(n - at, length)
            out.append((offset + at, take, key))
            length -= take
            at = 0
        else:
            at -= min(at, n)
    return out


def place(item, pieces):
    """The region of an item, and its address when the game runs. The map and
    the region must agree on where its bytes are."""
    address = int(item['load'], 16)
    for name, bank, first, length, _, _, runs_at in REGIONS:
        if item['bank'] == bank and first <= address < first + length:
            want = [(d['offset'], d['length'], d['xor']) for d in item['dsk']]
            if piece_at(pieces[name], address - first, item['length']) != want:
                sys.exit(f"{item['id']}: the map and the region {name} do not agree")
            return {'region': name, 'address': f'0x{address - first + runs_at:04X}'}
    sys.exit(f"{item['id']} is in no region")


def picture(item, where):
    row = {'id': item['id'], **where, 'kind': 'screen' if item['kind'] == 'panel-bitmap' else item['kind']}
    row.update({key: item[key] for key in ('width_bytes', 'height', 'count') if key in item})
    if item.get('masked'):
        row['masked'] = True
    if item.get('rows') == 'bottom-up':
        row['rows'] = 'bottom-up'
    if item.get('ink') == 'black':
        row['ink'] = 'black'
    group = item['group']
    row['sets'] = [group] if group in OWN_PALETTE else ['common', group] if group in STAGES else ['common']
    return row


def table(name, rows):
    return f' "{name}": [\n  ' + ',\n  '.join(json.dumps(r) for r in rows) + '\n ]'


def main():
    with open(os.path.join(HERE, 'dskmap.json')) as f:
        disk = json.load(f)
    pieces = {name: pieces_of(disk['extents'], bank, first, length, moved)
              for name, bank, first, length, _, moved, _ in REGIONS}
    # the copies that are only moved by 4 pixels are no pictures
    copies = {part['shifted'] for item in disk['items'] for key in ('frames', 'steps')
              for part in item.get(key, []) if 'shifted' in part}
    pictures, data = [], []
    for item in disk['items']:
        # game.cfg has the loading screen
        if item['group'] == 'loading':
            continue
        where = place(item, pieces)
        if item['kind'] in KINDS:
            if item['id'] not in copies:
                pictures.append(picture(item, where))
        elif item['kind'] not in ('code', 'stage-block'):
            data.append({'id': item['id'], **where, 'length': item['length']})
    tables = [
        table('regions', ({'name': name, 'page': page, 'first': f'0x{runs_at:04X}',
                           'pieces': [{'file': 1, 'offset': o, 'length': n} for o, n, _ in pieces[name]]}
                          for name, _, _, _, page, _, runs_at in REGIONS)),
        table('groups', ({'name': name, 'region': name, 'page': page, 'pages': pages, 'pictures': list(groups)}
                         for name, groups, page, pages in GROUPS)),
        table('sets', ({'name': name, 'first': first, 'count': count} for name, first, count in SETS)),
        table('pictures', pictures),
        table('data', data)]
    with open(os.path.join(TOP, 'gfx', 'pictures.json'), 'w') as f:
        f.write('{\n' + ',\n'.join(tables) + '\n}\n')
    with open(os.path.join(TOP, 'src', 'chase', 'pieces.h'), 'w') as f:
        f.write('/* Written by tools/dskmap/tables.py from dskmap.json. Do not edit.\n'
                ' * The pieces of each region: length, key. */\n#ifndef PIECES_H\n#define PIECES_H\n\n')
        for name, *_ in REGIONS:
            f.write(f'#define PIECES_{name.upper()} ' + ', '.join('{ %d, 0x%02X }' % (n, key) for _, n, key in pieces[name])
                    + '\n')
        f.write('\n#endif\n')


if __name__ == '__main__':
    main()

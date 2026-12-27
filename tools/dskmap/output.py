"""Write the item map, the pictures and the sounds."""

import json
import os

import dskimage
import render


def public(memory, item):
    out = {k: v for k, v in item.items() if not k.startswith('_')}
    for k in ('address', 'load', 'copied_to', 'sizes'):
        if k in out:
            out[k] = '%04X' % out[k]
    out['dsk'] = [dict(offset=o, length=n, xor=k) for o, n, k in memory.runs(item['bank'], item['load'], item['length'])]
    return out


def map_json(memory, found):
    head = dict(format=1, dsk=dict(length=dskimage.SIZE, md5=dskimage.MD5),
                note='offsets are DSK file positions; memory byte = file byte XOR xor',
                extents=[dict(offset=o, length=n, bank=b, address='%04X' % a, xor=k)
                         for o, n, b, a, k in memory.extents])
    lines = [json.dumps(public(memory, i)) for i in found]
    return json.dumps(head, indent=1)[:-2] + ',\n "items": [\n  ' + ',\n  '.join(lines) + '\n ]\n}\n'


def picture(item):
    s, k = item['_space'], item['kind']
    data = s.read(item['address'], item['length'])
    if k == 'bitmap':
        return render.bitmap(data, item['width_bytes'], item['height'], item['masked'], item['rows'] == 'bottom-up',
                             item.get('ink') == 'black')
    if k == 'font':
        size = item['height']
        return render.sheet([render.bitmap(data[i * size:(i + 1) * size], 1, size, black_ink=item.get('ink') == 'black') for i in range(item['count'])], 16, 2)
    return None


def write_all(memory, found, outdir):
    by_id = {i['id']: i for i in found}
    path = lambda *p: os.path.join(outdir, *p)
    groups = {}
    for item in found:
        img = picture(item)
        if img is None:
            continue
        if 'attributes' in item:
            a = by_id[item['attributes']]
            render.colour(img, a['_space'].read(a['address'], a['length']), a['columns'])
        os.makedirs(path(item['group']), exist_ok=True)
        img.save(path(item['group'], item['name'] + '.png'), 2)
        groups.setdefault(item['group'], []).append(img)
    for g, images in groups.items():
        render.sheet(images, 10).save(path('sheet-%s.png' % g), 2)
    screen = by_id['loading/screen']['_space'].read(0x4000, 0x1B00)
    render.display(screen, screen[0x1800:]).save(path('loading-screen.png'), 2)
    main = by_id['panel/bitmap']['_space']
    panel, attrs = main.read(0xE8D3, 0x800), main.read(0xF0D3, 0x100)
    render.display(panel, attrs, 64).save(path('panel.png'), 2)
    cars(by_id, path)
    helicopters(found, by_id, path)
    markings(by_id, path)
    briefing(by_id, path)
    sounds(found, path)
    maps(found, path)


def cars(by_id, path):
    frames = []
    for f in range(9):
        car = by_id['player/car%d' % (f + 1)]
        img = render.Image(80, 48)
        for p in car['parts']:
            b = picture(by_id[p['bitmap']])
            img.paste(b, p['x'] - 88, 44 - p['y_offset'] - b.h)
        frames.append(img)
    render.sheet(frames, 3).save(path('player-car.png'), 3)


def helicopters(found, by_id, path):
    images = []
    for i in found:
        if i['kind'] != 'helicopter-frame':
            continue
        img = render.Image(120, 64)
        for p in i['parts']:
            b = picture(by_id[p['bitmap']])
            y = p['y'] if p['y'] is not None else 0
            img.paste(b, 40 + p['x'], 56 + (-y if p['y'] is not None else 0) - b.h)
        images.append(img)
    render.sheet(images, 2).save(path('helicopters.png'), 3)


def markings(by_id, path):
    s = by_id['road/edges']['_space']
    images = []
    for v in range(6):
        for phase in range(8):
            r = s.read(0xE410 + v * 32 + phase * 4, 4)
            images.append(render.bitmap(bytes((r[0], r[1], 0, r[3])), 2, 1, True, black_ink=True))
    for v in range(3):
        for phase in range(8):
            images.append(render.bitmap(s.read(0xE4D0 + v * 16 + phase * 2, 2), 2, 1, black_ink=True))
    render.sheet(images, 8).save(path('road-markings.png'), 4)


def briefing(by_id, path):
    """Run the tile commands of the briefing screen."""
    s = by_id['briefing/layout']['_space']
    tiles = by_id['briefing/tiles']['address']
    img = render.Image(256, 128, render.PALETTE[0])
    p, colour, across, at = by_id['briefing/layout']['address'], 0, True, 0
    attr = [0] * 512
    while True:
        c = s.byte(p)
        p += 1
        if c == 0:
            break
        if c >= 0xF0:
            at = c << 8 | s.byte(p)
            p += 1
            continue
        if c >= 0xE0:
            across = c == 0xE1
            continue
        if c >= 0xD0:
            colour = c - 0xD0
            continue
        n = 1
        if c < 0x1F:
            n, c = c, s.byte(p)
            p += 1
        x, y = at & 31, (at >> 5 & 7) * 16 + (at >> 8 & 15)
        for _ in range(n):
            t = render.bitmap(s.read(tiles + (c - 0x1F) * 8, 8), 1, 8)
            for j in range(8):
                for i in range(8):
                    img.put(x * 8 + i, y + j, t.px[j][i])
            attr[y // 8 * 32 + x] = colour << 3
            if across:
                x += 1
            else:
                y += 8
        at = 0xF000 | (y & 15) << 8 | (y >> 4) << 5 | x
    render.colour(img, attr, 32).save(path('briefing-screen.png'), 2)


def sounds(found, path):
    os.makedirs(path('sounds'), exist_ok=True)
    for i in found:
        data = i['_space'].read(i['address'], i['length']) if i['kind'] in ('pcm4', 'pcm1') else b''
        name = path('sounds', i['name'] + '.wav')
        if i['kind'] == 'pcm4':
            # Each nibble is an AY volume level.
            level = [0, 1, 2, 3, 4, 6, 9, 14, 18, 28, 40, 55, 75, 105, 145, 200]
            render.wav(name, [28 + level[n] for b in data for n in (b >> 4, b & 15)], SPEECH_RATE)
        elif i['kind'] == 'pcm1':
            render.wav(name, [200 if b >> k & 1 else 56 for b in data for k in range(7, -1, -1)], DRUM_RATE)


SPEECH_RATE = 7940
DRUM_RATE = 43250


def maps(found, path):
    import items as walk
    out = {}
    for i in found:
        if i['kind'] == 'setup' and 'sections' in i:
            out[i['group']] = [dict(name=sec['name'], next=sec['next'],
                                    streams={k: walk.stream(i['_space'], k, a)[0] for k, a in sec['streams'].items()})
                               for sec in i['sections']]
    with open(path('stage-maps.json'), 'w') as f:
        json.dump(out, f, indent=1)

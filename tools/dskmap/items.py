"""Every item on the disk, found by fixed address or by following the game's own pointers.

Addresses are the ones that the running game uses. Stage data and the end
screen run at 5C00, so `bank` and `load` give the place that the loader puts them.
"""

STAGES = {1: (1, 0xC000), 2: (1, 0xE000), 3: (6, 0xC000), 4: (6, 0xE000), 5: (7, 0xC000)}
END = (7, 0xE000)
STAGE_LENGTH = 0x1AF0
OBJECT_HANDLERS = {0x914F: 'stretchy', 0x914A: 'stretchy', 0x92BF: 'flat', 0x9256: 'flat',
                   0x9230: 'light', 0x922B: 'light', 0x9030: 'overhead', 0: 'none'}
STREAMS = ('curvature', 'height', 'lanes', 'right', 'left', 'hazards')


class Space:
    """Memory as the game sees it, with one bank or relocated block in place."""

    def __init__(self, memory, bank, base=None, load=None):
        self.memory, self.bank, self.base, self.load = memory, bank, base, load

    def place(self, addr):
        if self.base is not None and self.base <= addr < self.base + 0x2000:
            return self.bank, self.load + addr - self.base
        return (0 if self.base is not None else self.bank), addr

    def read(self, addr, n):
        bank, at = self.place(addr)
        return self.memory.read(bank, at, n)

    def byte(self, addr):
        return self.read(addr, 1)[0]

    def word(self, addr):
        lo, hi = self.read(addr, 2)
        return lo | hi << 8


class Items(list):
    def add(self, space, group, name, addr, length, kind, **more):
        bank, load = space.place(addr)
        for old in self:
            if (old['bank'], old['load'], old['length'], old['kind']) == (bank, load, length, kind):
                return old
        item = dict(id='%s/%s' % (group, name), group=group, name=name, bank=bank, load=load,
                    address=addr, length=length, kind=kind, **more)
        item['_space'] = space
        self.append(item)
        return item

    def sprite(self, space, group, name, addr, width, height, masked, **more):
        # The playfield plotters work upwards and draw black ink on bright paper.
        rows = more.pop('rows', 'bottom-up')
        if rows == 'bottom-up':
            more['ink'] = 'black'
        return self.add(space, group, name, addr, width * height * (2 if masked else 1), 'bitmap',
                        width_bytes=width, height=height, masked=masked, rows=rows, **more)

    def descriptor(self, space, group, name, at):
        """A 7-byte bitmap descriptor: width, flags, height, bitmap, bitmap shifted by 4 pixels."""
        width, flags, height = space.read(at, 3)
        first, shifted = space.word(at + 3), space.word(at + 5)
        out = {'bitmap': self.sprite(space, group, name, first, width, height, bool(flags & 1))['id'],
               'flipped': bool(flags & 2)}
        if shifted != first:
            out['shifted'] = self.sprite(space, group, name + '-s', shifted, width, height, bool(flags & 1))['id']
        return out

    def lods(self, space, group, name, at, count=6):
        frames = [self.descriptor(space, group, '%s-%d' % (name, i + 1), at + i * 7) for i in range(count)]
        return self.add(space, group, name + '-sizes', at, count * 7, 'size-table', frames=frames)

    def depth_set(self, space, group, name, at, bias=0):
        """Ten (x offset, size offset) pairs, nearest first. A part of a stretchy object
        points at the height field of the size, 2 bytes in; `bias` takes that off."""
        base = space.word(at) - bias
        steps, spans = [], None
        for i in range(10):
            x, offset = space.read(at + 2 + i * 2, 2)
            image = self.descriptor(space, group, '%s-%d' % (name, offset // 7 + 1), base + offset)
            steps.append(dict(x_offset=x if x < 128 else x - 256, **image))
        return self.add(space, group, name + '-depths', at, 22, 'depth-set', sizes=base + bias, steps=steps)

    def stretchy(self, space, group, name, at):
        parts, p = [], at
        while space.byte(p) != 1:
            depths = space.word(p + 1)
            parts.append(dict(scale=space.byte(p),
                              set=self.depth_set(space, group, '%s-part%d' % (name, len(parts) + 1), depths, 2)['id']))
            p += 3
        return self.add(space, group, name, at, p + 1 - at, 'stretchy', parts=parts)


def common(items, m):
    s = Space(m, 0)
    add, spr = items.add, items.sprite
    add(s, 'loading', 'screen', 0x4000, 0x1B00, 'screen')
    # Panel. It is a linear 256x64 bitmap in display file order plus eight attribute rows.
    add(s, 'panel', 'bitmap', 0xE8D3, 0x800, 'panel-bitmap', width_bytes=32, height=64)
    add(s, 'panel', 'attributes', 0xF0D3, 0x100, 'attributes', columns=32, count_rows=8,
        note='the copy to 5800 is 256 bytes')
    for i in range(3):
        spr(s, 'panel', 'turbo-icon-%d' % (i + 1), 0x76F0 + i * 56, 2, 14, True)
    add(s, 'fonts', 'main', 0xA258, 41 * 7, 'font', width_bytes=1, height=7, count=41, charset='! ( ) , . 0-9 A-Z')
    add(s, 'fonts', 'digits', 0xDF40, 150, 'font', width_bytes=1, height=15, count=10, charset='0-9')
    add(s, 'fonts', 'mini', 0xDFD6, 186, 'font', width_bytes=1, height=6, count=31, charset="A-Z . , ! space '")
    add(s, 'briefing', 'messages', 0x7798, 0x40, 'overlay-text')
    add(s, 'briefing', 'layout', 0x77D8, 0xCF, 'tile-commands')
    add(s, 'briefing', 'tiles', 0x78A7, 45 * 8, 'font', width_bytes=1, height=8, count=45, charset='tiles')
    for name, at in (('nancy', 0x7BE9), ('raymond', 0x7C9D), ('tony', 0x7D51)):
        face(items, s, 'faces', name, at)
    items.stretchy(s, 'scenery', 'short-pole', 0x7E05)
    for i, at in enumerate((0x7E38, 0x7E4E, 0x7E64, 0x7E7A, 0x7E90, 0x7EA6)):
        items.depth_set(s, 'scenery', 'lamp-post-%d' % (i + 1), at, 2)
    items.depth_set(s, 'scenery', 'tunnel-light', 0xE1C7)
    # Effects.
    for i in range(6):
        items.lods(s, 'effects', 'fire%d' % (i + 1), 0xE090 + i * 42)
    items.lods(s, 'effects', 'perp-smoke', 0xE18C)
    items.descriptor(s, 'effects', 'arrow-here', 0xE1B6)
    for name, at in (('arrow-left', 0xE1BD), ('arrow-right', 0xE1C2)):
        w, f, h = s.read(at, 3)
        spr(s, 'effects', 'arrow', s.word(at + 3), w, h, bool(f & 1))
        add(s, 'effects', name, at, 5, 'descriptor', width_bytes=w, height=h, flipped=bool(f & 2))
    for i in range(4):
        spr(s, 'effects', 'debris-%d' % (i + 1), 0xCE88 + i * 12, 1, 6, True)
    add(s, 'effects', 'debris-paths', 0xCE11, 0x77, 'table')
    add(s, 'effects', 'fire-list', 0xCDD2, 12, 'table')
    add(s, 'effects', 'perp-smoke-offsets', 0xCDDE, 12, 'table')
    add(s, 'effects', 'perp-smoke-paths', 0xCDEA, 39, 'table')
    # Player car.
    for f in range(9):
        parts = []
        for p, (name, w, masked, x) in enumerate((('body', 5, False, 104), ('top', 5, True, 104),
                                                  ('bottom', 5, True, 104), ('left', 1, True, 96),
                                                  ('right', 1, True, 144))):
            at = 0xCEB8 + f * 20 + p * 4
            y, rows = s.read(at, 2)
            it = spr(s, 'player', 'car%d-%s' % (f + 1, name), s.word(at + 2), w, rows, masked)
            parts.append(dict(part=name, bitmap=it['id'], y_offset=y, x=x))
        add(s, 'player', 'car%d' % (f + 1), 0xCEB8 + f * 20, 20, 'car-frame', parts=parts,
            turn=f % 3, pitch=('level', 'up', 'down')[f // 3])
    for i in range(3):
        at = 0xCF6C + i * 4
        spr(s, 'player', 'shadow-%d' % (i + 1), s.word(at + 2), 7, s.byte(at + 1), True)
    for i in range(4):
        at = 0xCF78 + i * 6
        spr(s, 'player', 'smoke-%d' % (i + 1), s.word(at + 4), s.byte(at), s.byte(at + 1), True)
    add(s, 'player', 'overlay-frames', 0xCF90, 117, 'table', count=39, record='y, x, offset into overlay-images')
    for i in range(6):
        at = 0xD005 + i * 4
        rows, w = s.read(at, 2)
        spr(s, 'player', ('beacon', 'beacon-lit', 'crash-burst', 'beacon-fit-1', 'beacon-fit-2', 'beacon-fit-3')[i], s.word(at + 2), w, rows, True)
    add(s, 'player', 'overlay-images', 0xD005, 24, 'table', count=6, record='rows, width, address')
    add(s, 'player', 'jump-table', 0xB023, 20, 'table', count=10, record='pitch, y offset')
    add(s, 'player', 'jump-parameters', 0xB037, 10, 'table', count=5, record='jump-table offset, frames')
    # Road.
    add(s, 'road', 'edges', 0xE410, 192, 'edge-markings', count=6, phases=8,
        record='left mask, byte 0, right mask, byte 1')
    add(s, 'road', 'lane-lines', 0xE4D0, 48, 'lane-markings', count=3, phases=8, record='two bytes')
    add(s, 'road', 'bend-out', 0xE500, 64, 'words', count=32)
    add(s, 'road', 'bend-in', 0xE540, 192, 'words', count=96)
    add(s, 'road', 'scale-y', 0xE600, 176, 'table', count=8, record='22 bytes, one per depth')
    add(s, 'road', 'scale-x', 0xE6B0, 176, 'table', count=8, record='22 bytes, one per depth')
    add(s, 'road', 'left-delta-x', 0xE760, 176, 'table', count=8, record='22 bytes, one per depth')
    add(s, 'road', 'horizon-rates', 0xB806, 32, 'table')
    # Traffic.
    add(s, 'traffic', 'lane-positions', 0xA7C5, 4, 'table')
    add(s, 'traffic', 'speeds-before-sighting', 0xA7C9, 4, 'table')
    add(s, 'traffic', 'speeds-after-sighting', 0xA7CD, 4, 'table')
    add(s, 'traffic', 'car-template', 0xA601, 20, 'table')
    add(s, 'traffic', 'wobble', 0xACB9, 40, 'table')
    add(s, 'traffic', 'wobble-by-speed', 0xACE1, 10, 'table', count=5, record='start index, frames')
    # Text.
    add(s, 'text', 'attract', 0x8285, 0x12D, 'overlay-text')
    add(s, 'text', 'results-and-alerts', 0x8C36, 0x137, 'overlay-text')
    add(s, 'text', 'radio', 0x961D, 0x9887 - 0x961D, 'strings')
    add(s, 'text', 'radio-blocks', 0x9887, 0x9923 - 0x9887, 'chatter-blocks')
    add(s, 'text', 'panel-words', 0x9D2F, 17, 'strings')
    add(s, 'sound', 'effects', 0x891A, 36, 'table', count=9, record='D, E, routine address')
    add(s, 'sound', 'crash', 0x895A, 93, 'pcm1')
    add(s, 'sound', 'thud', 0x89CD, 32, 'table', note='speaker hold times')
    add(s, 'game', 'start-state', 0xA11C, 47, 'table', note='copied to A14B at the start of a stage')
    for name, at, n in (('fork-hazards', 0xE296, 8), ('fork-objects', 0xE29E, 6),
                        ('fork-curvature', 0xE2A4, 6), ('fork-height', 0xE2AA, 5), ('fork-lanes', 0xE2AF, 2)):
        add(s, 'road', name, at, n, 'stream')
    add(s, 'road', 'fork-exit', 0xE2B1, 0x2D, 'stream')
    add(s, 'road', 'escape-scene', 0xE282, 0x14, 'stream')
    add(s, 'road', 'escape-setup', 0x86F8, 34, 'setup')
    # Fades. The start-up code copies the first three before use.
    add(s, 'fades', 'table', 0xE863, 24, 'table', count=8, record='frames, mask address', copied_to=0xEC00)
    add(s, 'fades', 'square', 0xE87B, 40, 'font', width_bytes=1, height=8, count=5, charset='frames', ink='black', copied_to=0xEB00)
    add(s, 'fades', 'diamond', 0xE8A3, 48, 'font', width_bytes=1, height=8, count=6, charset='frames', ink='black', copied_to=0xEA00)
    add(s, 'fades', 'others', 0xE364, 144, 'font', width_bytes=1, height=8, count=18, charset='frames', ink='black')


def face(items, s, group, name, at):
    items.sprite(s, group, name, at, 4, 40, False, rows='top-down', attributes='%s/%s-attributes' % (group, name))
    items.add(s, group, name + '-attributes', at + 160, 20, 'attributes', columns=4, count_rows=5)


def stage(items, m, n):
    bank, load = STAGES[n]
    s = Space(m, bank, 0x5C00, load)
    g = 'stage%d' % n
    w = lambda a: s.word(a)
    items.add(s, g, 'all', 0x5C00, STAGE_LENGTH, 'stage-block')
    items.sprite(s, g, 'backdrop', 0x5C00, 10, 24, False)
    items.add(s, g, 'header', 0x5CF0, 42, 'header')
    items.add(s, g, 'difficulty', 0x5D1A, 3, 'table', record='car delay, lane change delay, approach delay')
    face(items, s, g, 'target-face', w(0x5CF0) - 160)
    if w(0x5CF2):
        face(items, s, g, 'pilot-face', w(0x5CF2))
    items.add(s, g, 'ground-colour', 0x5CF4, 2, 'attributes', columns=2, count_rows=1)
    items.lods(s, g, 'target-car', w(0x5D10))
    for i in range(4):
        items.lods(s, g, 'traffic-%s' % 'abcd'[i], w(0x5D12 + i * 2))
    for i in range(2):
        if w(0x5D0C + i * 2):
            items.lods(s, g, 'dust-%d' % (i + 1), w(0x5D0C + i * 2))
        at = w(0x5CF6) + i * 3
        items.lods(s, g, ('light-obstacle', 'heavy-obstacle')[i], w(at + 1))
    items.add(s, g, 'obstacles', w(0x5CF6), 6, 'table', count=2, record='collision width, size table')
    right, left = w(0x5CFA) + 7, w(0x5D00) + 7
    count = (left - right) // 7
    for side, base in (('right', right), ('left', left)):
        objects = []
        for i in range(count):
            at = base + i * 7
            arg, handler = w(at + 3), w(at + 5)
            o = dict(id=i + 1, hit=[s.byte(at), s.byte(at + 1)], speed_cap=s.byte(at + 2),
                     draw=OBJECT_HANDLERS[handler])
            name = 'object%d-%s' % (i + 1, side)
            if arg >= 0x5C00 and arg < 0x76F0:
                if o['draw'] == 'flat':
                    o['item'] = items.depth_set(s, g, name, arg)['id']
                elif o['draw'] in ('stretchy', 'overhead'):
                    o['item'] = items.stretchy(s, g, name, arg)['id']
                    if o['draw'] == 'overhead':
                        depths = w(arg + 1)
                        items.add(s, g, name + '-spans', depths + 22, 30, 'spans', count=10,
                                  record='rows, address of one fill byte per row')
                        for k in range(10):
                            q = depths + 22 + k * 3
                            items.add(s, g, '%s-fill%d' % (name, k + 1), w(q + 1), s.byte(q), 'fill-rows')
            elif arg:
                o['item'] = {0x7E05: 'scenery/short-pole', 0xE1C7: 'scenery/tunnel-light-depths'}[arg]
            objects.append(o)
        items.add(s, g, 'objects-' + side, base, count * 7, 'object-table', objects=objects)
    if w(0x5D08):
        for f in range(2):
            helicopter(items, s, g, f, w(0x5D08 + f * 2))
    items.add(s, g, 'target-report', w(0x5D04), w(0x5D06) - w(0x5D04), 'chatter-blocks')
    items.add(s, g, 'arrest-text', w(0x5D06), w(0x5CF6) - w(0x5D06), 'overlay-text')
    maps(items, s, g)


def helicopter(items, s, g, f, at):
    parts = []
    for i in range(6):
        p = s.word(at + i * 2)
        y = None if i == 5 else s.byte(p)
        p += i < 5
        x = s.byte(p)
        d = p + 1
        width, flags, height = s.read(d, 3)
        name = 'helicopter%d-%s' % (f + 1, 'shadow' if i == 5 else 'part%d' % (i + 1))
        it = items.sprite(s, g, name, s.word(d + 3), width, height, bool(flags & 1))
        parts.append(dict(bitmap=it['id'], x=x - 256 if x > 127 else x,
                          y=None if y is None else (y - 256 if y > 127 else y), flags=flags))
    items.add(s, g, 'helicopter%d' % (f + 1), at, 12, 'helicopter-frame', parts=parts)


def stream(s, kind, at):
    """Decode one map stream up to its jump, fork or join."""
    out, p = [], at
    while True:
        b = s.byte(p)
        if b:
            if kind == 'lanes':
                out.append((b, s.byte(p + 1)))
                p += 2
            elif kind == 'hazards':
                out.append(('wait', b))
                p += 1
            else:
                out.append((b >> 4, b & 15))
                p += 1
            continue
        c = s.byte(p + 1)
        if c == 0:
            return out, p + 4 - at, ('goto', s.word(p + 2))
        if c == 1:
            return out, p + 2 - at, ('join',)
        if c == 2:
            return out, p + 6 - at, ('fork', s.word(p + 2), s.word(p + 4))
        out.append(('command', c))
        p += 2


def maps(items, s, g):
    """Follow the six streams together. The attract mode starts at the loop section."""
    queue = [('start', [s.word(0x5D1F + i * 2) + 1 for i in range(6)])]
    queue.insert(0, ('loop', [s.word(0x5D2D + i * 2) + 1 for i in range(6)]))
    seen, sections = {}, []
    while queue:
        name, at = queue.pop(0)
        if tuple(at) in seen:
            continue
        seen[tuple(at)] = name
        section = dict(name=name, streams={}, next=None)
        ends = []
        for kind, a in zip(STREAMS, at):
            data, n, end = stream(s, kind, a)
            items.add(s, g, 'map-%s-%s' % (name, kind), a, n, 'stream', stream=kind)
            section['streams'][kind] = a
            ends.append(end)
        kinds = {e[0] for e in ends}
        section['next'] = [list(e) for e in ends]
        if kinds == {'fork'}:
            queue.append(('left', [e[1] for e in ends]))
            queue.append(('right', [e[2] for e in ends]))
        elif kinds == {'goto'}:
            queue.append(('merge', [e[1] for e in ends]))
        sections.append(section)
    items.add(s, g, 'map-setup', 0x5D1D, 14, 'setup', sections=sections)
    items.add(s, g, 'map-attract-setup', 0x5D2B, 14, 'setup')


def title(items, m):
    s = Space(m, 3)
    table = 0xD296
    for i in range(115):
        rows, code = s.read(table + i * 4, 2)
        items.sprite(s, 'title', 'image%d' % i, s.word(table + i * 4 + 2), {6: 2, 7: 1}.get(code, code), rows * 2,
                     False, rows='top-down', index=i)
    items.add(s, 'title', 'image-table', table, 460, 'table', count=115, record='rows / 2, width code, address')
    items.add(s, 'title', 'speed-curve', 0xD272, 36, 'table')
    items.add(s, 'title', 'text-and-scenes', 0xCC50, 0xD272 - 0xCC50, 'title-scenes',
              scenes=[0xCCB7, 0xCD4F, 0xCF10, 0xCFCD, 0xD16C])
    items.add(s, 'title', 'high-score-text', 0xC3AF, 0xC59E - 0xC3AF, 'positioned-text')
    items.add(s, 'title', 'menu-text', 0xFC29, 0xFD97 - 0xFC29, 'positioned-text')
    items.add(s, 'title', 'key-names', 0xFF95, 0x10000 - 0xFF95, 'strings')
    items.add(s, 'music', 'note-periods', 0xEFBC, 0xF07C - 0xEFBC, 'words', count=96)
    items.add(s, 'music', 'arpeggios', 0xF07C, 0xF123 - 0xF07C, 'music-data')
    items.add(s, 'music', 'envelopes', 0xF123, 0xF1AE - 0xF123, 'music-data')
    items.add(s, 'music', 'tunes', 0xF225, 28, 'tune-table', count=4, record='tempo, three channel lists')
    items.add(s, 'music', 'patterns', 0xF241, 0xF7AA - 0xF241, 'music-data')
    items.add(s, 'music', 'drum-1', 0xF8F2, 104, 'pcm1')
    items.add(s, 'music', 'drum-2', 0xF95A, 224, 'pcm1')
    items.add(s, 'music', 'drum-scripts', 0xFA75, 0xFB99 - 0xFA75, 'music-data')


def ending(items, m):
    s = Space(m, END[0], 0x5C00, END[1])
    items.add(s, 'ending', 'all', 0x5C00, STAGE_LENGTH, 'stage-block')
    for i, at in enumerate((0x60E1, 0x6489, 0x6831, 0x6BE1)):
        items.sprite(s, 'ending', 'picture%d' % (i + 1), at, 13, 64, False, rows='top-down',
                     attributes='ending/picture%d-attributes' % (i + 1))
        items.add(s, 'ending', 'picture%d-attributes' % (i + 1), at + 832, 104, 'attributes', columns=13, count_rows=8)
    for i, (at, h) in enumerate(((0x6F81, 37), (0x70A9, 35), (0x71C1, 34), (0x72D1, 32))):
        items.sprite(s, 'ending', 'handshake%d' % (i + 1), at, 8, h, False, rows='top-down')
    items.add(s, 'ending', 'handshake-frames', 0x5FA5, 18, 'table', count=6, record='rows, address')
    items.add(s, 'ending', 'script', 0x5CFE, 0x5E0A - 0x5CFE, 'end-script')
    items.add(s, 'ending', 'text', 0x5C6E, 0x5CFE - 0x5C6E, 'chatter-blocks')
    items.add(s, 'music', 'ending-drum-2', 0x74F5, 94, 'pcm1')
    items.add(s, 'music', 'ending-drum-1', 0x7553, 160, 'pcm1')
    items.add(s, 'music', 'ending-patterns', 0x762B, 23, 'music-data')
    items.add(s, 'music', 'ending-data', 0x7642, 0x76F0 - 0x7642, 'music-data')


def speech(items, m):
    s, main = Space(m, 4), Space(m, 0)
    for i, name in enumerate(('giddy-up', 'lets-go', 'hold-on', 'times-up', 'start-noise')):
        at = 0x8122 + i * 4
        items.add(s, 'speech', name, main.word(at + 2), main.word(at), 'pcm4', index=i + 1)
    items.add(main, 'speech', 'table', 0x8122, 20, 'table', count=5, record='length, address in bank 4')


CODE = [
    (0x8014, 0x23, 'load a stage'), (0x805D, 0x34, 'siren'), (0x8096, 0x14, 'write AY registers'),
    (0x80AA, 0x3B, 'engine sound'), (0x8136, 0x5D, 'play speech'), (0x81AA, 0x5E, 'call bank 3'),
    (0x820F, 0x76, 'attract mode'), (0x83B5, 0x153, 'main loop'), (0x8508, 0x62, 'attract mode driver'),
    (0x856A, 0x16A, 'briefing screen'), (0x871A, 0xA0, 'game over scene'), (0x87BA, 0x9A, 'stage set-up'),
    (0x8A35, 0x201, 'target caught'), (0x8D6D, 0x9A, 'fades'), (0x8E20, 0xA5, 'overlay text'),
    (0x8EC5, 0x78, 'smash bar'), (0x8F3D, 0xF3, 'draw scenery and traffic'), (0x9030, 0x11A, 'draw overhead objects'),
    (0x914A, 0xE1, 'draw stretchy objects'), (0x922B, 0x24F, 'draw objects and clip'),
    (0x947A, 0x17C, 'unmasked plotters'), (0x95F9, 0x13, 'random numbers'), (0x9923, 0x262, 'radio messages'),
    (0x9BAD, 0xF3, 'clock and continue'), (0x9CA0, 0x8F, 'score and bonuses'), (0x9D40, 0x1E5, 'panel'),
    (0x9F77, 0x133, 'text'), (0xA0B4, 0x63, 'controls'), (0xA377, 0x1E0, 'scenery collisions'),
    (0xA557, 0x95, 'object positions'), (0xA615, 0x1B0, 'target driver'), (0xA7D1, 0xDA, 'traffic spawner'),
    (0xA8AB, 0x88, 'traffic driver'), (0xA933, 0xE3, 'dust and stones'), (0xAA16, 0x162, 'helicopter'),
    (0xAB78, 0x141, 'obstacles'), (0xACEB, 0x93, 'traffic collisions'), (0xAD7E, 0x12F, 'traffic projection'),
    (0xAEAD, 0x176, 'draw traffic'), (0xB041, 0x2B5, 'player car driver'), (0xB2F6, 0x1B4, 'player car state and drawing'),
    (0xB4AA, 0x7D, 'sighting and smash'), (0xB527, 0x18D, 'draw player car'), (0xB6B4, 0x152, 'masked plotters'),
    (0xB826, 0x8A, 'horizon scroll'), (0xB8B0, 0x122, 'road state per segment'), (0xB9D2, 0x175, 'road edges and fork'),
    (0xBB47, 0xD5, 'fork exit'), (0xBC1C, 0x1BD, 'copy playfield to screen'), (0xBDD9, 0x2E6, 'map reader'),
    (0xC0BF, 0x206, 'tunnel'), (0xC2C5, 0x5D7, 'draw road'), (0xC8C1, 0x2C1, 'draw forked road'),
    (0xCBAC, 0x16C, 'curve projection'), (0xCD18, 0x9C, 'height projection'), (0xCDB4, 0x16, 'small multiply'),
]


def code(items, m):
    s = Space(m, 0)
    for at, n, name in CODE:
        items.add(s, 'code', name.replace(' ', '-'), at, n, 'code')
    items.add(Space(m, 3), 'code', 'title-screen', 0xC59E, 0xCC50 - 0xC59E, 'code')
    items.add(Space(m, 3), 'code', 'music-player', 0xEB9E, 0xEFAF - 0xEB9E, 'code')
    items.add(Space(m, 3), 'code', 'music-phrases', 0xF1AE, 0x75, 'code')


def collect(m):
    items = Items()
    common(items, m)
    for n in STAGES:
        stage(items, m, n)
    code(items, m)
    title(items, m)
    ending(items, m)
    speech(items, m)
    return items

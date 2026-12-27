#!/usr/bin/env python3
"""check.py NAME FILE: checks what auto.lua wrote for a scenario of run.sh."""
import sys

name, path = sys.argv[1:]
if name.startswith('menu-'):
    # menu.lua: each control as the menu has set it, a pause and its end, the quit
    lines = [line.split() for line in open(path)]
    tried = [w for w in lines if w[0] == 'control']
    wrong = [w[1] + ' ' + w[2] for w in tried if w[3] != w[4]]
    said = {tuple(w[:-1]): int(w[-1]) for w in lines if w[0] in ('pause', 'quit')}
    if {w[1] for w in tried} != {'right', 'left', 'brake', 'gas', 'gear', 'turbo', 'pause', 'quit'}:
        wrong.append('not every control')
    if said.get(('pause', 'stood')) != 0 or said.get(('pause', 'went'), 0) < 40:
        wrong.append('the pause')
    if said.get(('quit',)) != 3:
        wrong.append('the end of the game')
    print('%-13s %s  %s' % (name, 'FAIL ' + '; '.join(wrong) if wrong else 'ok', ' '.join(w[2] for w in tried)))
    sys.exit(bool(wrong))

rows = []
inputs = {}
for line in open(path):
    time, *fields = line.split()
    if time == 'input':
        inputs[fields[0]] = fields[1] == fields[2]
        continue
    row = dict(f.split('=', 1) for f in fields)
    row['time'] = float(time)
    rows.append(row)
rows = [r for r in rows if int(r['frame']) > 4]
CONTROLS = {'right', 'left', 'brake', 'gas', 'gear', 'turbo'}
bad = []


def num(row, key):
    return int(row[key])


def expect(what, ok):
    if not ok:
        bad.append(what)


def rate(rows):
    """Pictures a second."""
    a, b = rows[0], rows[-1]
    return 50 * (num(b, 'frame') - num(a, 'frame')) / max(1, num(b, 'tick') - num(a, 'tick'))


def first(key, value):
    return next((r for r in rows if int(r[key]) == value), None)


if not rows:
    print('%-7s FAIL the game did not start' % name)
    sys.exit(1)
note = ''
expect('sprites that show their own tiles', all(num(r, 'bad') == 0 for r in rows))
expect('the colours of the stage', all(num(r, 'colours') == 0 for r in rows))
if name == 'worst':
    busy = [r for r in rows if r['time'] > 27]
    note = '%.1f pictures a second' % rate(busy)
    expect('49.5 pictures a second', rate(busy) >= 49.5)
elif name in ('left', 'right'):
    note = '%.1f pictures a second, to segment %d' % (rate(rows), num(rows[-1], 'seg'))
    expect('48 pictures a second', rate(rows) >= 48)
    expect('the way through the tunnel', num(rows[-1], 'seg') > 790)
    expect('no sprite left out', all(num(r, 'drop') == 0 for r in rows))
    segs = [num(r, 'seg') for r in rows]
    expect('a road that only goes forward', all(b >= a for a, b in zip(segs, segs[1:])))
elif name == 'catch':
    steps = [first('caught', n) for n in range(1, 8)]
    expect('each step of the arrest', all(steps))
    if all(steps):
        # 100,000 for stage 1 and 5,000 for each second
        gain = int(steps[4]['score']) - int(steps[3]['score'])
        note = 'a bonus of %d with %s seconds left' % (gain, steps[3]['clock'])
        expect('the bonus', gain == 100000 + 5000 * int(steps[3]['clock']))
        expect('the end of the stage', any(num(r, 'end') == 1 for r in rows))
    expect('stage 2 after it', num(rows[-1], 'stage') == 2 and num(rows[-1], 'seg') > 20)
elif name == 'over':
    states = []
    for r in rows:
        if not states or states[-1] != num(r, 'state'):
            states.append(num(r, 'state'))
    note = 'clock states %s' % states
    expect('time up and game over', states[:4] == [0, 1, 2, 4])
    expect('the end of the stage', any(num(r, 'end') == 2 for r in rows))
    expect('a new game', states[-1] == 0 and rows[-1]['score'] == '00000000')
elif name in ('keys', 'kempston', 'md'):
    note = ' '.join(sorted(inputs))
    expect('each control on its own', set(inputs) == CONTROLS and all(inputs.values()))
elif name == 'pause':
    times = [r['time'] for r in rows]
    gap = max(b - a for a, b in zip(times, times[1:]))
    note = '%.1f seconds with no picture' % gap
    expect('4 seconds of pause', 3.8 < gap < 4.4)
    expect('the game goes on', num(rows[-1], 'speed') > 0)
elif name == 'hz60':
    a, b = rows[0], rows[-1]
    real = (num(b, 'frame') - num(a, 'frame')) / (b['time'] - a['time'])
    note = '%.1f pictures a second, to segment %d' % (real, num(b, 'seg'))
    expect('50 pictures a second', real >= 50)
    expect('the way of 50 Hz', num(b, 'seg') > 380)
elif name == 'whole':
    ends = [n for n in range(1, 6) if any(num(r, 'stage') == n and num(r, 'caught') == 4 for r in rows)]
    note = 'arrests %s, %.1f pictures a second' % (ends, rate(rows))
    expect('five arrests', ends == [1, 2, 3, 4, 5])
    last = max((i for i, r in enumerate(rows) if num(r, 'stage') == 5), default=0)
    after = rows[last + 1:]
    expect('a new game', after and num(after[0], 'stage') == 1 and after[0]['score'] == '00000000'
           and num(after[-1], 'seg') > 20)
else:
    seen = [r for r in rows if num(r, 'stage') == int(name[-1]) and num(r, 'end') == 0]
    note = '%.1f pictures a second, to segment %d' % (rate(seen), num(seen[-1], 'seg'))
    expect('48 pictures a second', rate(seen) >= 48)
    expect('the way through the fork', num(seen[-1], 'seg') > 600)
    if name in ('stage2', 'stage4'):
        way = [num(r, 'heli') for r in seen]
        expect('the helicopter comes and goes', 2 in way and way[-1] == 0)
print('%-7s %s  %s' % (name, 'FAIL no: ' + '; '.join(bad) if bad else 'ok', note))
sys.exit(bool(bad))

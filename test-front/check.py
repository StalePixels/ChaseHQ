"""Checks the run of one test: check.py NAME FOLDER. front.lua wrote front.txt
there, with a line for each frame."""
import os
import sys

name, folder = sys.argv[1:]
rows = []
for line in open(os.path.join(folder, 'front.txt')):
    words = line.split()
    row = {k: int(v) for k, v in (w.split('=') for w in words[1:])}
    row['time'] = float(words[0])
    rows.append(row)
bad, note = [], ''


def expect(what, ok):
    if not ok:
        bad.append(what)


def first(key, value, start=0):
    return next((r for r in rows if r['time'] >= start and r[key] == value), None)


if name.startswith('scene'):
    # the fiftieths that the original's scripts of the scene take
    want = [154, 76, 105, 41, 169][int(name[5]) - 1]
    a, b = first('front_sound', 1), first('front_music', 1)
    took = round((b['time'] - a['time']) * 50) if a and b else 0
    note = '%d fiftieths for %d' % (took, want)
    expect('a scene at the speed of the original', want <= took <= want + 12)
elif name == 'controls':
    # quit SPACE, pause Q, turbo 1, gear A, gas B, brake C, left D, right ENTER
    want = [0x20, 0x25, 0x24, 0x26, 0x00, 0x0F, 0x16, 0x21]
    got = [rows[-1]['controls+%d' % i if i else 'controls'] for i in range(8)]
    note = ' '.join('%02X' % k for k in got)
    expect('the eight keys', got == want)
    expect('a start with the new gear key', rows[-1]['runs'] == 1)
elif name == 'attract':
    music, drums = first('front_music', 1), first('front_music', 2)
    expect('the music, then its last drums', music and drums and music['time'] < drums['time'])
    seen = [r for r in rows if r['speed/2'] > 300]
    note = 'the drive from %.1f s' % seen[0]['time'] if seen else ''
    expect('a drive after them', seen and seen[0]['time'] > drums['time'])
    expect('the title again', seen and first('front_sound', 1, seen[-1]['time']))
elif name == 'briefing':
    states = []
    for r in rows:
        # another bank can be there when the script reads it
        if r['radio_on'] < 4 and (not states or states[-1] != r['radio_on']):
            states.append(r['radio_on'])
    note = 'radio %s' % states
    expect('a report, then an answer', states == [0, 1, 2, 3, 0])
    expect('the end of the screen', rows[-1]['runs'] == 1)
elif name == 'scores':
    far = max(r['cars+2/2'] for r in rows if r['time'] > 5)
    note = 'the target got to %d segments' % far
    expect('a target that gets away', far >= 22 and not rows[-1]['cars'])
    ram = open(os.path.join(folder, 'ram-029.00.bin'), 'rb').read()
    # the third row of the original's table, in the title's data
    at = 53 * 0x2000 + 0x0403 + 2 * 33
    row = ram[at:at + 31]
    expect('the score in its place', row[:13] == b'3RD   9345000')
    expect('the stage and the play', (row[18:19], row[25:26]) == (b'1', b'1'))
    # which letters depends on the frames that the keys fall on
    name3 = bytes(c & 0x7F for c in row[28:31])
    expect('three letters, and the end of the name', name3.isalpha() and name3.isupper() and row[30] & 0x80)
    expect('the end of the screen', rows[-1]['runs'] == 1)
elif name == 'ending':
    last = rows[-1]
    got = '%02X%02X%02X%02X' % tuple(last[k] for k in ('score+3', 'score+2', 'score+1', 'score'))
    note = 'a score of ' + got
    expect('the last bonus', got == '10345000')
print('%-9s %s  %s' % (name, 'FAIL no: ' + '; '.join(bad) if bad else 'ok', note))
sys.exit(bool(bad))

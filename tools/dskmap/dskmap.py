#!/usr/bin/env python3
"""Map and extract the parts of the Chase H.Q. +3 disk image.

  dskmap.py DSK OUTDIR          write PNG, WAV and JSON files to OUTDIR
  dskmap.py DSK --map FILE      write only the item map: addresses and formats, no game data
"""

import argparse
import hashlib
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import dskimage
import items
import output


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('dsk')
    ap.add_argument('outdir', nargs='?')
    ap.add_argument('--map', metavar='FILE')
    args = ap.parse_args()
    if not args.outdir and not args.map:
        ap.error('give an output folder or --map FILE')
    with open(args.dsk, 'rb') as f:
        dsk = f.read()
    md5 = hashlib.md5(dsk).hexdigest()
    if len(dsk) != dskimage.SIZE or md5 != dskimage.MD5:
        sys.exit('not the expected disk image: %d bytes, MD5 %s' % (len(dsk), md5))
    memory = dskimage.Memory(dsk)
    found = items.collect(memory)
    text = output.map_json(memory, found)
    if args.map:
        with open(args.map, 'w') as f:
            f.write(text)
    if args.outdir:
        os.makedirs(args.outdir, exist_ok=True)
        with open(os.path.join(args.outdir, 'dskmap.json'), 'w') as f:
            f.write(text)
        output.write_all(memory, found, args.outdir)


if __name__ == '__main__':
    main()

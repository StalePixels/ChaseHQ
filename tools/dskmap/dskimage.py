"""Read the Chase H.Q. +3 disk image and rebuild the memory that its loader makes.

Every byte of the rebuilt memory keeps the DSK file offset and the XOR key
that it came from, so any address can be turned back into a file position.
"""

SIZE = 168192
MD5 = '428dc442223b318f84cbf727fa94e37b'

# One row per loader descriptor:
# (bank paged at C000, track, sector C id, first sector id, sector size, address, length, XOR key)
LOAD = [
    (0, 0x07, 0x02, 0x0A, 0x200, 0x8000, 0x0500, 0x9B),   # second-stage loader
    (0, 0x26, 0x12, 0x01, 0x200, 0x4000, 0x0D80, 0xB0),   # loading screen, first half
    (0, 0x27, 0x15, 0x01, 0x200, 0x4D80, 0x0D80, 0x43),   # loading screen, second half
    (0, 0x12, 0x16, 0x02, 0x200, 0x8500, 0x1200, 0xC9),   # main block
    (0, 0x11, 0x15, 0x02, 0x200, 0x9700, 0x1200, 0x5F),
    (0, 0x10, 0x13, 0x02, 0x200, 0xA900, 0x0900, 0xF6),
    (0, 0x0F, 0x04, 0x06, 0x200, 0xBA00, 0x1200, 0xDB),
    (0, 0x13, 0x01, 0x01, 0x200, 0xB200, 0x0800, 0x81),
    (0, 0x03, 0x01, 0x04, 0x100, 0xCC00, 0x0400, 0x7B),
    (0, 0x03, 0x01, 0x08, 0x200, 0xD000, 0x0800, 0x7C),
    (0, 0x09, 0x2F, 0x03, 0x200, 0xD800, 0x0800, 0xFA),
    (0, 0x0A, 0x0B, 0x05, 0x200, 0xE000, 0x0A00, 0x0E),
    (0, 0x0E, 0x4C, 0x01, 0x200, 0xEA00, 0x1200, 0x63),
    (0, 0x13, 0x01, 0x05, 0x200, 0xFC00, 0x0400, 0xC7),
]
for _bank, _track in ((1, 0x14), (6, 0x17), (7, 0x1A), (3, 0x1D), (4, 0x21)):
    for _i, _key in enumerate((0x2F, 0xAA, 0xAB, 0x55)):
        if _i == 3 and _bank not in (3, 4):
            break
        LOAD.append((_bank, _track + _i, 1, 1, 0x200, 0xC000 + _i * 0x1200,
                     0x0A00 if _i == 3 else 0x1200, _key))


def sectors(dsk):
    """{(track, C id, sector id): (file offset, length)} for an extended DSK."""
    found = {}
    pos = 0x100
    for index in range(dsk[0x30] * dsk[0x31]):
        size = dsk[0x34 + index] * 256
        if not size:
            continue
        data = pos + 0x100
        for s in range(dsk[pos + 0x15]):
            info = pos + 0x18 + s * 8
            length = dsk[info + 6] | dsk[info + 7] << 8 or 128 << dsk[info + 3]
            found.setdefault((index, dsk[info], dsk[info + 2]), (data, length))
            data += length
        pos += size
    return found


class Memory:
    """The eight RAM banks at the moment the game starts."""

    def __init__(self, dsk):
        self.dsk = dsk
        self.banks = [bytearray(0x4000) for _ in range(8)]
        self.src = [[None] * 0x4000 for _ in range(8)]
        self.extents = []
        table = sectors(dsk)
        for row in LOAD:
            self._load(table, *row)
        self.loader = self._copy(0, 0x8000, 0x500)
        # The loader moves the main block down.
        self._put(0, 0x76F0, self._copy(0, 0x8500, 0x7AF0))
        # It moves the top of banks 1, 6 and 7 up by 0x500.
        for bank in (1, 6, 7):
            self._put(bank, 0xE000, self._copy(bank, 0xDB00, 0x1B01))

    def where(self, bank, addr):
        slot = addr >> 14
        return {1: 5, 2: 2}.get(slot, bank), addr & 0x3FFF

    def _load(self, table, bank, track, cid, sector, size, addr, length, key):
        done = 0
        while done < length:
            offset, have = table[(track, cid, sector)]
            n = min(size, have, length - done)
            self.extents.append((offset, n, bank, addr + done, key))
            for i in range(n):
                b, o = self.where(bank, addr + done + i)
                self.banks[b][o] = self.dsk[offset + i] ^ key
                self.src[b][o] = (offset + i, key)
            done += n
            sector += 1

    def _copy(self, bank, addr, n):
        out = []
        for i in range(n):
            b, o = self.where(bank, addr + i)
            out.append((self.banks[b][o], self.src[b][o]))
        return out

    def _put(self, bank, addr, cells):
        for i, (value, src) in enumerate(cells):
            b, o = self.where(bank, addr + i)
            self.banks[b][o] = value
            self.src[b][o] = src

    def read(self, bank, addr, n):
        out = bytearray()
        for i in range(n):
            b, o = self.where(bank, addr + i)
            out.append(self.banks[b][o])
        return bytes(out)

    def runs(self, bank, addr, n):
        """[[file offset, length, XOR key], ...] for a range of memory."""
        out = []
        for i in range(n):
            b, o = self.where(bank, addr + i)
            src = self.src[b][o]
            off, key = src if src else (None, None)
            if out and out[-1][2] == key and off is not None and out[-1][0] + out[-1][1] == off:
                out[-1][1] += 1
            elif out and off is None and out[-1][0] is None:
                out[-1][1] += 1
            else:
                out.append([off, 1, key])
        return out

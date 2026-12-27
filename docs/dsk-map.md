# Chase H.Q. disk map

This is the map of `Chase HQ.dsk`, the +3 disk image that the importer reads. It gives the position and format of the data, and describes how the original routines behave so that the new engine can match them.

`tools/dskmap/dskmap.json` has the same items in machine-readable form, with every bitmap, size table and map stream listed one by one. `tools/dskmap/dskmap.py DSK OUTDIR` writes the pictures, sounds and decoded maps to a folder. `dskmap.py DSK --map FILE` writes the JSON alone.

All addresses and offsets are hexadecimal. Sizes in pixels and speeds are decimal. A position is written `offset+length^key`, where `offset` is a byte position in the DSK file and each byte is `file byte XOR key`. An address is written `bank:address`, with the bank that is paged at C000. A dash in place of the bank means fixed memory below C000. Stage data runs at 5C00, so its address in use follows in brackets.

## Disk layout

The image is an extended DSK, 168192 bytes, MD5 `428dc442223b318f84cbf727fa94e37b`. It has one side and tracks 0 to 39, with gaps where tracks 1, 6 and 8 have no data. There is no file system. Sector sizes, sector numbers and cylinder ids differ from track to track, so find sectors by the ids in the track headers and never by calculation.

There is no compression anywhere. The protection is a decoder that the importer does not need. The only transformation on the data is the XOR with one byte per load block.

The original loads in three steps. The boot sector (offset 200) loads track 0 to 7E10. That code decodes itself and loads a sector loader to 8000. The sector loader works through a list of blocks: track, cylinder id, first sector, sector size, address, length and XOR key.

| Bank | Address | Length | XOR | Track | DSK offset |
|---|---|---|---|---|---|
| 0 | 8000 | 500 | 9B | 7, first sector 0A | 04800 |
| 0 | 4000 | D80 | B0 | 38, first sector 01 | 27400 |
| 0 | 4D80 | D80 | 43 | 39, first sector 01 | 28300 |
| 0 | 8500 | 1200 | C9 | 18, first sector 02 | 0F800 |
| 0 | 9700 | 1200 | 5F | 17, first sector 02 | 0E500 |
| 0 | A900 | 900 | F6 | 16, first sector 02 | 0D200 |
| 0 | BA00 | 1200 | DB | 15, first sector 06 | 0BF00 |
| 0 | B200 | 800 | 81 | 19, first sector 01 | 10B00 |
| 0 | CC00 | 400 | 7B | 3, first sector 04 | 01F00 |
| 0 | D000 | 800 | 7C | 3, first sector 08 | 02300 |
| 0 | D800 | 800 | FA | 9, first sector 03 | 05B00 |
| 0 | E000 | A00 | 0E | 10, first sector 05 | 06C00 |
| 0 | EA00 | 1200 | 63 | 14, first sector 01 | 0AC00 |
| 0 | FC00 | 400 | C7 | 19, first sector 05 | 11300 |
| 1 | C000 | 1200 | 2F | 20, first sector 01 | 11E00 |
| 1 | D200 | 1200 | AA | 21, first sector 01 | 13100 |
| 1 | E400 | 1200 | AB | 22, first sector 01 | 14400 |
| 6 | C000 | 1200 | 2F | 23, first sector 01 | 15700 |
| 6 | D200 | 1200 | AA | 24, first sector 01 | 16A00 |
| 6 | E400 | 1200 | AB | 25, first sector 01 | 17D00 |
| 7 | C000 | 1200 | 2F | 26, first sector 01 | 19000 |
| 7 | D200 | 1200 | AA | 27, first sector 01 | 1A300 |
| 7 | E400 | 1200 | AB | 28, first sector 01 | 1B600 |
| 3 | C000 | 1200 | 2F | 29, first sector 01 | 1C900 |
| 3 | D200 | 1200 | AA | 30, first sector 01 | 1DC00 |
| 3 | E400 | 1200 | AB | 31, first sector 01 | 1EF00 |
| 3 | F600 | A00 | 55 | 32, first sector 01 | 20200 |
| 4 | C000 | 1200 | 2F | 33, first sector 01 | 21500 |
| 4 | D200 | 1200 | AA | 34, first sector 01 | 22800 |
| 4 | E400 | 1200 | AB | 35, first sector 01 | 23B00 |
| 4 | F600 | A00 | 55 | 36, first sector 01 | 24E00 |

After loading, two moves happen before the game starts at E816:

- Bank 0 view: 8500 to FFEF moves down to 76F0. The main program is then at 76F0 to F1DF.
- Banks 1, 6 and 7: DB00 to F600 moves up to E000. The second half of each bank then starts at E000. DB00 to DFFF keeps a copy of the first bytes that moved, which the game does not use.

`dskimage.py` does the same loads and moves, and keeps the file offset of every byte.

Tracks 2, 4, 5, 11, 12, 13 and 37 hold only the fill byte 7B. The rest of the sectors that the loader does not read hold leftover bytes. Their purpose is unknown, and the game never reads them.

## Memory when the game runs

| Place | Contents |
|---|---|
| 4000 | Screen |
| 5B00 | Copy of the backdrop, moved right by 4 pixels |
| 5C00 to 76EF | The current stage, 1AF0 bytes, copied from its bank |
| 76F0 to E80F | Shared graphics, code and tables |
| E300 to E363, E800 to EFFF | Work tables, rebuilt each pass. EE00 is the road buffer |
| F000 to FFFF | Playfield back buffer, 256x128 pixels |
| Bank 1 | Stage 1 at C000, stage 2 at E000 |
| Bank 6 | Stage 3 at C000, stage 4 at E000 |
| Bank 7 | Stage 5 at C000, end screen program at E000 |
| Bank 3 | Title screen, menus, high scores, title music |
| Bank 4 | Speech |

`8014` copies a stage. The table at 8037 has a paging byte and an address high byte for each stage. Stage 6 is the end screen, which runs at 5C00 as a program.

## Bitmap formats

One bit is one pixel, bit 7 on the left, bytes left to right. There is no colour in any playfield sprite. The playfield is black ink on bright paper, so in its sprites a 1 bit is dark and a 0 bit is light. `ink` is `black` for them in the JSON.

- **Plain.** One byte per 8 pixels. The plotter overwrites what is behind it, so its 0 bits are paper.
- **Masked.** Two bytes per 8 pixels: first an AND mask, then the pixels to OR.
- **Row order.** Playfield sprites store the bottom row first, because the plotters work upwards. So do the backdrops. Faces, fonts, tiles, title and end pictures store the top row first.

The playfield plotters do not shift. A sprite lands on an 8-pixel column. Small sizes have a second copy, moved right by 4 pixels, for positions between columns.

**Size descriptor.** 7 bytes: width in bytes, flags, height, address of the bitmap, address of the 4-pixel copy. Flag bit 0 is masked, bit 1 is draw mirrored. The turn signs that point left are the right-pointing bitmaps with bit 1 set.

**Size table.** Six descriptors in a row, nearest first. Cars, obstacles and dust use entry `min(distance - 1, 10) / 2`.

**Depth set.** 22 bytes: address of a descriptor list, then ten pairs of bytes. The pair for `min(distance, 10)` gives a signed x offset, and the byte offset of the descriptor. In a part of a stretchy object that offset points at the height byte, 2 bytes into the descriptor.

**Stretchy object.** A list of parts from the ground up, 3 bytes each: a scale code and the address of a depth set. A 1 ends the list. Code 2 draws the bitmap once. The other codes repeat the bitmap upwards until it fills a height, which is a fraction of the perspective height at that distance:

| Code | Height |
|---|---|
| 3 | 3/2 |
| 4 | 1/2 |
| 5 | 9/8 |
| 6 | 3/8 |
| 7 | 3/4 |
| 8 | 1/4 |
| 9 | 1 |
| 10 and up | 2 |

This is how trees, poles, lamps and buildings are built. The height that earlier parts have used is taken off.

**Overhead object.** A stretchy object for the supports, and after the first depth set a table of ten 3-byte entries: a row count, and the address of one fill byte per row. Each row is a solid span between the two road sides, from the bottom up, and the lowest is one and a half times the object's unit of height over the road. Stages 3 and 5 have one, object 2 of the left side.

In the tables below, `m` is masked and `s` is the copy moved by 4 pixels. The number before the address is the DSK offset of the first byte. A bitmap can cross a sector or track, so take the full list of runs from the JSON.

## Loading screen, panel and fonts

| Item | DSK offset+length^key | Bank:address | Length | Size | Format |
|---|---|---|---|---|---|
| screen | 27400+D80^B0, 28300+D80^43 | -:4000 | 1B00 |  | display file, then attributes |

| Item | DSK offset+length^key | Bank:address | Length | Size | Format |
|---|---|---|---|---|---|
| bitmap | 0B8E3+51D^63, 11300+2E3^C7 | 0:E8D3 | 800 | 256x64 | display file order |
| attributes | 115E3+100^C7 | 0:F0D3 | 100 | 32x8 cells | attribute bytes, row by row |
| turbo-icon-1 | 0F800+38^C9 | -:76F0 | 38 | 16x14 | masked bitmap, bottom-up |
| turbo-icon-2 | 0F838+38^C9 | -:7728 | 38 | 16x14 | masked bitmap, bottom-up |
| turbo-icon-3 | 0F870+38^C9 | -:7760 | 38 | 16x14 | masked bitmap, bottom-up |

The panel is the top 64 rows of the screen. Digits are drawn over it: score at 4126, time at 412F, speed at 4132, distance at 4191 (screen addresses). The messages line is at 45C1 and the speaker's face at 4036. The two roof lights are attribute cells at 5820 and 583B, 5 wide and 4 high, and flash by their BRIGHT bit.

| Item | DSK offset+length^key | Bank:address | Length | Size | Format |
|---|---|---|---|---|---|
| main | 0D968+11F^F6 | -:A258 | 11F | 8x7 | 41 images, one byte wide, top-down |
| digits | 0AF50+96^63 | 0:DF40 | 96 | 8x15 | 10 images, one byte wide, top-down |
| mini | 0AFE6+BA^63 | 0:DFD6 | BA | 8x6 | 31 images, one byte wide, top-down |

The main font order is `! ( ) , .` then 0 to 9, then A to Z, 7 rows each, with no space. The mini font order is A to Z, then `. , !`, space and apostrophe, 6 rows each, drawn on a 5-pixel pitch.

## Faces

| Item | DSK offset+length^key | Bank:address | Length | Size | Format |
|---|---|---|---|---|---|
| nancy | 0FCF9+A0^C9 | -:7BE9 | A0 | 32x40 | plain bitmap, top-down |
| nancy-attributes | 0FD99+14^C9 | -:7C89 | 14 | 4x5 cells | attribute bytes, row by row |
| raymond | 0FDAD+A0^C9 | -:7C9D | A0 | 32x40 | plain bitmap, top-down |
| raymond-attributes | 0FE4D+14^C9 | -:7D3D | 14 | 4x5 cells | attribute bytes, row by row |
| tony | 0FE61+A0^C9 | -:7D51 | A0 | 32x40 | plain bitmap, top-down |
| tony-attributes | 0FF01+14^C9 | -:7DF1 | 14 | 4x5 cells | attribute bytes, row by row |

A face is a 32x40 plain bitmap, top row first, then 20 attribute bytes. The stage data holds the target's face, and the helicopter pilot's in stages 2 and 4.

## Briefing screen

| Item | DSK offset+length^key | Bank:address | Length | Size | Format |
|---|---|---|---|---|---|
| messages | 0F8A8+40^C9 | -:7798 | 40 |  | overlay text |
| layout | 0F8E8+CF^C9 | -:77D8 | CF |  | tile commands |
| tiles | 0F9B7+168^C9 | -:78A7 | 168 | 8x8 | 45 images, one byte wide, top-down |

The layout is a command list for `8638`:

| Byte | Meaning |
|---|---|
| 00 | End |
| 01 to 1E | Repeat the tile named by the next byte this many times |
| 1F to CF | Draw tile (byte - 1F) |
| D0 to DF | Set paper colour, 0 to 15 with bright, for the tiles that follow. D0 leaves the attributes as they are |
| E1, E2 | Draw across, draw down |
| F0 to FF | Back buffer address, this byte is the high byte and the next is the low byte |

The target's car appears in the middle from the bottom up, one row a pass, except in stage 5, which hides it. The two signal meters are random walks from 0 to 7.

## Player car

| Item | DSK offset+length^key | Bank:address | Length | Size | Format |
|---|---|---|---|---|---|
| car1-body | 06DFB+46^0E | 0:D3EB | 46 | 40x14 | plain bitmap, bottom-up |
| car1-top | 070B2+5A^0E | 0:D6A2 | 5A | 40x9 | masked bitmap, bottom-up |
| car1-bottom | 0710C+3C^0E | 0:D6FC | 3C | 40x6 | masked bitmap, bottom-up |
| car1-left | 07148+1C^0E | 0:D738 | 1C | 8x14 | masked bitmap, bottom-up |
| car1-right | 07164+1C^0E | 0:D754 | 1C | 8x14 | masked bitmap, bottom-up |
| car1 | 05FC8+14^FA | 0:CEB8 | 14 |  | car frame |
| car2-body | 06E41+55^0E | 0:D431 | 55 | 40x17 | plain bitmap, bottom-up |
| car2-top | 07180+50^0E | 0:D770 | 50 | 40x8 | masked bitmap, bottom-up |
| car2-bottom | 071D0+28^0E | 0:D7C0 | 28 | 40x4 | masked bitmap, bottom-up |
| car2-left | 071F8+1A^0E | 0:D7E8 | 1A | 8x13 | masked bitmap, bottom-up |
| car2-right | 07212+1A^0E | 0:D802 | 1A | 8x13 | masked bitmap, bottom-up |
| car2 | 05FDC+14^FA | 0:CECC | 14 |  | car frame |
| car3-body | 06E96+50^0E | 0:D486 | 50 | 40x16 | plain bitmap, bottom-up |
| car3-top | 0722C+5A^0E | 0:D81C | 5A | 40x9 | masked bitmap, bottom-up |
| car3-bottom | 07286+28^0E | 0:D876 | 28 | 40x4 | masked bitmap, bottom-up |
| car3-left | 072AE+18^0E | 0:D89E | 18 | 8x12 | masked bitmap, bottom-up |
| car3-right | 072C6+1E^0E | 0:D8B6 | 1E | 8x15 | masked bitmap, bottom-up |
| car3 | 05FF0+14^FA | 0:CEE0 | 14 |  | car frame |
| car4-body | 06EE6+46^0E | 0:D4D6 | 46 | 40x14 | plain bitmap, bottom-up |
| car4-top | 072E4+64^0E | 0:D8D4 | 64 | 40x10 | masked bitmap, bottom-up |
| car4-bottom | 07348+3C^0E | 0:D938 | 3C | 40x6 | masked bitmap, bottom-up |
| car4-left | 07384+1A^0E | 0:D974 | 1A | 8x13 | masked bitmap, bottom-up |
| car4-right | 0739E+1C^0E | 0:D98E | 1C | 8x14 | masked bitmap, bottom-up |
| car4 | 06004+14^FA | 0:CEF4 | 14 |  | car frame |
| car5-body | 06F2C+55^0E | 0:D51C | 55 | 40x17 | plain bitmap, bottom-up |
| car5-top | 073BA+5A^0E | 0:D9AA | 5A | 40x9 | masked bitmap, bottom-up |
| car5-bottom | 07414+28^0E | 0:DA04 | 28 | 40x4 | masked bitmap, bottom-up |
| car5-left | 0743C+18^0E | 0:DA2C | 18 | 8x12 | masked bitmap, bottom-up |
| car5-right | 07454+1C^0E | 0:DA44 | 1C | 8x14 | masked bitmap, bottom-up |
| car5 | 06018+14^FA | 0:CF08 | 14 |  | car frame |
| car6-body | 06F81+4B^0E | 0:D571 | 4B | 40x15 | plain bitmap, bottom-up |
| car6-top | 07470+5A^0E | 0:DA60 | 5A | 40x9 | masked bitmap, bottom-up |
| car6-bottom | 074CA+3C^0E | 0:DABA | 3C | 40x6 | masked bitmap, bottom-up |
| car6-left | 07506+16^0E | 0:DAF6 | 16 | 8x11 | masked bitmap, bottom-up |
| car6-right | 0751C+1E^0E | 0:DB0C | 1E | 8x15 | masked bitmap, bottom-up |
| car6 | 0602C+14^FA | 0:CF1C | 14 |  | car frame |
| car7-body | 06FCC+46^0E | 0:D5BC | 46 | 40x14 | plain bitmap, bottom-up |
| car7-top | 0753A+50^0E | 0:DB2A | 50 | 40x8 | masked bitmap, bottom-up |
| car7-bottom | 0758A+3C^0E | 0:DB7A | 3C | 40x6 | masked bitmap, bottom-up |
| car7-left | 075C6+1A^0E | 0:DBB6 | 1A | 8x13 | masked bitmap, bottom-up |
| car7-right | 075E0+1C^0E | 0:DBD0 | 1C | 8x14 | masked bitmap, bottom-up |
| car7 | 06040+14^FA | 0:CF30 | 14 |  | car frame |
| car8-body | 07012+50^0E | 0:D602 | 50 | 40x16 | plain bitmap, bottom-up |
| car8-top | 075FC+4^0E, 0AC00+4C^63 | 0:DBEC | 50 | 40x8 | masked bitmap, bottom-up |
| car8-bottom | 0AC4C+28^63 | 0:DC3C | 28 | 40x4 | masked bitmap, bottom-up |
| car8-left | 0AC74+1A^63 | 0:DC64 | 1A | 8x13 | masked bitmap, bottom-up |
| car8-right | 0AC8E+1A^63 | 0:DC7E | 1A | 8x13 | masked bitmap, bottom-up |
| car8 | 06054+14^FA | 0:CF44 | 14 |  | car frame |
| car9-body | 07062+50^0E | 0:D652 | 50 | 40x16 | plain bitmap, bottom-up |
| car9-top | 0ACA8+50^63 | 0:DC98 | 50 | 40x8 | masked bitmap, bottom-up |
| car9-bottom | 0ACF8+28^63 | 0:DCE8 | 28 | 40x4 | masked bitmap, bottom-up |
| car9-left | 0AD20+1A^63 | 0:DD10 | 1A | 8x13 | masked bitmap, bottom-up |
| car9-right | 0AD3A+1E^63 | 0:DD2A | 1E | 8x15 | masked bitmap, bottom-up |
| car9 | 06068+14^FA | 0:CF58 | 14 |  | car frame |
| shadow-1 | 0AD58+A8^63 | 0:DD48 | A8 | 56x12 | masked bitmap, bottom-up |
| shadow-2 | 0AE00+A8^63 | 0:DDF0 | A8 | 56x12 | masked bitmap, bottom-up |
| shadow-3 | 0AEA8+A8^63 | 0:DE98 | A8 | 56x12 | masked bitmap, bottom-up |
| smoke-1 | 062FB+5^FA, 06C00+7B^0E | 0:D1EB | 80 | 32x16 | masked bitmap, bottom-up |
| smoke-2 | 06C7B+80^0E | 0:D26B | 80 | 32x16 | masked bitmap, bottom-up |
| smoke-3 | 06CFB+80^0E | 0:D2EB | 80 | 32x16 | masked bitmap, bottom-up |
| smoke-4 | 06D7B+80^0E | 0:D36B | 80 | 32x16 | masked bitmap, bottom-up |
| overlay-frames | 060A0+75^FA | 0:CF90 | 75 |  | y, x, offset into overlay-images |
| beacon | 061D5+E^FA | 0:D0C5 | E | 8x7 | masked bitmap, bottom-up |
| beacon-lit | 061E3+54^FA | 0:D0D3 | 54 | 24x14 | masked bitmap, bottom-up |
| crash-burst | 06237+78^FA | 0:D127 | 78 | 24x20 | masked bitmap, bottom-up |
| beacon-fit-1 | 062AF+10^FA | 0:D19F | 10 | 16x4 | masked bitmap, bottom-up |
| beacon-fit-2 | 062BF+24^FA | 0:D1AF | 24 | 16x9 | masked bitmap, bottom-up |
| beacon-fit-3 | 062E3+18^FA | 0:D1D3 | 18 | 8x12 | masked bitmap, bottom-up |
| overlay-images | 06115+18^FA | 0:D005 | 18 |  | rows, width, address |
| jump-table | 0C333+14^DB | -:B023 | 14 |  | pitch, y offset |
| jump-parameters | 0C347+A^DB | -:B037 | A |  | jump-table offset, frames |

A car frame has five parts, 4 bytes each: y offset, rows, address. The body is plain and the rest is masked. The body, the top and the bottom are 40 pixels wide at x 104. The two sides are 8 pixels wide, at x 96 and x 144. The base row is y 117 of the playfield, less the jump height.

Frame number = turn (0 straight, 1 turning, 2 hard) + pitch (0 level, 3 up, 6 down). Frames for a left and a right turn are the same data, mirrored. One wheel off the road adds 3 to the frame on alternate steps, which shakes the car.

`overlay-frames` has 3-byte records for the roof beacon, the crash burst and the animation that fits the beacon.

## Effects and shared scenery

| Item | DSK offset+length^key | Bank:address | Length | Size | Format |
|---|---|---|---|---|---|
| arrow-left | 0B1CD+5^63 | 0:E1BD | 5 | 24x21 | descriptor |
| arrow-right | 0B1D2+5^63 | 0:E1C2 | 5 | 24x21 | descriptor |
| debris-paths | 05F21+77^FA | 0:CE11 | 77 |  | bytes |
| fire-list | 05EE2+C^FA | 0:CDD2 | C |  | bytes |
| perp-smoke-offsets | 05EEE+C^FA | 0:CDDE | C |  | bytes |
| perp-smoke-paths | 05EFA+27^FA | 0:CDEA | 27 |  | bytes |

| Set | Bitmaps, nearest first |
|---|---|
| fire1 | 0FBC1 0:7AB1 32x16; 0FC41 0:7B31 24x8 m; 0FCA1 0:7B91 16x5 m; 0FCB5 0:7BA5 16x5 m s; 0FCA5 0:7B95 16x4 m; 0FCB9 0:7BA9 16x4 m s; 0FCA9 0:7B99 16x3 m; 0FCBD 0:7BAD 16x3 m s; 0FCAD 0:7B9D 16x2 m; 0FCC1 0:7BB1 16x2 m s |
| fire2 | 0FC01 0:7AF1 32x16; 0FC71 0:7B61 24x8 m; 0FCC9 0:7BB9 16x6 m; 0FCE1 0:7BD1 16x6 m s; 0FCCD 0:7BBD 16x5 m; 0FCE5 0:7BD5 16x5 m s; 0FCD1 0:7BC1 16x4 m; 0FCE9 0:7BD9 16x4 m s; 0FCD5 0:7BC5 16x3 m; 0FCED 0:7BDD 16x3 m s |
| fire3 | 0FBD5 0:7AC5 32x11; 0FC4D 0:7B3D 24x6 m; 0FCB1 0:7BA1 16x1 m; 0FCC5 0:7BB5 16x1 m s |
| fire4 | 0FC15 0:7B05 32x11; 0FC7D 0:7B6D 24x6 m; 0FCD9 0:7BC9 16x2 m; 0FCF1 0:7BE1 16x2 m s |
| fire5 | 0FBE9 0:7AD9 32x6; 0FC5F 0:7B4F 24x3 m |
| fire6 | 0FC29 0:7B19 32x6; 0FC8F 0:7B7F 24x3 m; 0FCDD 0:7BCD 16x1 m; 0FCF5 0:7BE5 16x1 m s |
| perp-smoke | 0FB1F 0:7A0F 16x13 m; 0FB53 0:7A43 16x11 m; 0FB7F 0:7A6F 16x9 m; 0FBA3 0:7A93 8x7 m; 0FBB1 0:7AA1 8x5 m; 0FBBB 0:7AAB 8x3 m |
| arrow-here | 0612D 0:D01D 24x28 m |
| arrow | 0612D 0:D01D 24x21 m |
| debris | 05F98 0:CE88 8x6 m; 05FA4 0:CE94 8x6 m; 05FB0 0:CEA0 8x6 m; 05FBC 0:CEAC 8x6 m |

| Set | Bitmaps, nearest first |
|---|---|
| short-pole-part1 | 10035 0:7F25 8x2 m; 10041 0:7F31 8x2 m; 1004D 0:7F3D 8x1 m; 10057 0:7F47 8x1 m s; 10061 0:7F51 8x1 m; 1006B 0:7F5B 8x1 m s; 10075 0:7F65 16x1 m; 10089 0:7F79 16x1 m s |
| short-pole-part2 | 10039 0:7F29 8x2 m; 10045 0:7F35 8x2 m; 1004F 0:7F3F 8x2 m; 10059 0:7F49 8x2 m s; 10063 0:7F53 8x2 m; 1006D 0:7F5D 8x2 m s; 10079 0:7F69 16x2 m; 1008D 0:7F7D 16x2 m s |
| lamp-post-5 | 1003D 0:7F2D 8x2 m; 10049 0:7F39 8x2 m; 10053 0:7F43 8x2 m; 1005D 0:7F4D 8x2 m s; 10067 0:7F57 8x2 m; 10071 0:7F61 8x2 m s; 10081 0:7F71 16x2 m; 10095 0:7F85 16x2 m s |
| tunnel-light | 0B217 0:E207 16x16; 0B237 0:E227 16x12; 0B24F 0:E23F 8x8; 0B257 0:E247 8x6; 0B25D 0:E24D 8x5; 0B262 0:E252 16x6 m; 0B27A 0:E26A 16x6 m s |

The fire sets are in pairs: an even and an odd animation frame at three heights, for smash levels 4, 5 and 6.

## Fades

| Item | DSK offset+length^key | Bank:address | Length | Size | Format |
|---|---|---|---|---|---|
| table | 0B873+18^63 | 0:E863 | 18 |  | frames, mask address |
| square | 0B88B+28^63 | 0:E87B | 28 | 8x8 | 5 images, one byte wide, top-down |
| diamond | 0B8B3+30^63 | 0:E8A3 | 30 | 8x8 | 6 images, one byte wide, top-down |
| others | 0B374+90^63 | 0:E364 | 90 | 8x8 | 18 images, one byte wide, top-down |

A fade ORs an 8x8 pattern over the playfield in black ink, one pattern a pass. `table` picks one of four patterns forwards or backwards. The start-up code copies three of these blocks to EC00, EB00 and EA00, and the table addresses are the copies.

## Road tables

| Item | DSK offset+length^key | Bank:address | Length | Size | Format |
|---|---|---|---|---|---|
| edges | 0B420+C0^63 | 0:E410 | C0 |  | edge markings |
| lane-lines | 0B4E0+30^63 | 0:E4D0 | 30 |  | lane markings |
| bend-out | 0B510+40^63 | 0:E500 | 40 |  | little-endian words |
| bend-in | 0B550+C0^63 | 0:E540 | C0 |  | little-endian words |
| scale-y | 0B610+B0^63 | 0:E600 | B0 |  | 22 bytes, one per depth |
| scale-x | 0B6C0+B0^63 | 0:E6B0 | B0 |  | 22 bytes, one per depth |
| left-delta-x | 0B770+B0^63 | 0:E760 | B0 |  | 22 bytes, one per depth |
| horizon-rates | 0CB16+20^DB | -:B806 | 20 |  | bytes |
| fork-hazards | 0B2A6+8^63 | 0:E296 | 8 |  | stream |
| fork-objects | 0B2AE+6^63 | 0:E29E | 6 |  | stream |
| fork-curvature | 0B2B4+6^63 | 0:E2A4 | 6 |  | stream |
| fork-height | 0B2BA+5^63 | 0:E2AA | 5 |  | stream |
| fork-lanes | 0B2BF+2^63 | 0:E2AF | 2 |  | stream |
| fork-exit | 0B2C1+2D^63 | 0:E2B1 | 2D |  | stream |
| escape-scene | 0B292+14^63 | 0:E282 | 14 |  | stream |
| escape-setup | 10808+22^C9 | -:86F8 | 22 |  | setup |

`scale-y`, `scale-x` and `left-delta-x` each have eight rows of 22 bytes. The row is the top three bits of the position within the current road segment (`fast_counter`, A21D). The column is the distance in segments.

An edge marking has six variants, two for each of three widths: the pair alternates along the road to make the stripes. The low three bits of x pick one of eight 4-byte records. Lane lines have three widths, with eight 2-byte records each.

## Stages

A stage block starts with the backdrop at 5C00, 80x24 pixels, plain, bottom row first, and a header at 5CF0:

| Address | Contents |
|---|---|
| 5CF0 | Address of the target's face attributes. The bitmap is the 160 bytes before it |
| 5CF2 | Address of the pilot's face, or 0 |
| 5CF4 | Ground attribute, twice |
| 5CF6 | Obstacle table: light then heavy, 3 bytes each: collision width, size table |
| 5CFA, 5D00 | Right and left object tables, less 7 because object ids start at 1 |
| 5CF8, 5CFE | The same tables at the draw argument, for the renderer |
| 5CFC, 5D02 | Right and left entries of the short pole, for forks |
| 5D04 | Target report for the briefing |
| 5D06 | Arrest text |
| 5D08, 5D0A | The two helicopter frames. Stages 2 and 4 only |
| 5D0C, 5D0E | Dust size tables. Stages 1 and 3 only |
| 5D10 | Target car size table |
| 5D12 | Four traffic car size tables. The last is the same car as the target |
| 5D1A | Traffic spawn delay, target lane change delay, target approach delay |
| 5D1D | Road position, then the six stream addresses for the start, each less 1 |
| 5D2B | The same for the attract mode, which starts in the loop section |

An object table entry is 7 bytes: two collision limits, the speed left after a crash, the draw argument and the draw routine. The routine is 914F or 914A for a stretchy object on the right or left, 92BF or 9256 for a flat one, 9230 or 922B for a tunnel light, and 9030 for an overhead one. Object 1 is always the tunnel light and object 3 the short pole.

A helicopter frame is six part addresses. Each part is y offset, x offset and a size descriptor. The sixth has no y offset and is drawn at road level.

### Map streams

A stage has six streams: curvature, height, lanes, right objects, left objects and hazards. They advance together. Curvature, height and lanes step once per road segment. The objects and hazards step on every other segment, so their counts are half as long.

| Stream | Format |
|---|---|
| Curvature | High nibble is the length. Low nibble: 0 straight, 1 to 3 right, 9 to B left. The road buffer holds twice the signed value |
| Height | High nibble is the length. Low nibble less 8 is the slope, from -7 up to +7 down |
| Lanes | Two bytes: length, road type |
| Objects | High nibble is the length, low nibble the object id, 0 for none |
| Hazards | A length, or a command |

In every stream a 0 byte starts a command:

| Command | Meaning |
|---|---|
| 0, address | Continue at the address |
| 1 | End of the fork, continue in the branch taken |
| 2, address, address | Fork: left branch, right branch |
| 3 | Hazards only: no obstacles |
| 4, 5, 6 | Hazards only: light obstacle on the left, on the right, both |
| 7, 8, 9 | Hazards only: heavy obstacle on the left, on the right, both |
| A, B, C | Hazards only: direction arrow off, left, right. B and C also set the correct branch |
| D, E | Hazards only: allow traffic, stop traffic |
| F | Hazards only: helicopter leaves |
| 11, 12 | Hazards only: helicopter arrives and points left, right |

| Road type | Meaning |
|---|---|
| 00 | Four lanes |
| 81, 82 | Three lanes, on the left, on the right |
| 01, 02, 03 | Two lanes, left, middle, right |
| BD, 8E | Four to three lanes, left, right |
| AD, 9E | Three to four lanes, left, right |
| 2D, 1F | Two to three lanes, left, right |
| 3D, 0F | Three to two lanes, left, right |
| 45, 41, 59 | Tunnel entrance, inside, exit |
| C1 | Dirt track |
| ED | Fork |

The bits:

| Bit | Meaning |
|---|---|
| 0, 1 | The left edge: 0 with four lanes, else 1 more than the lanes that are closed on the left |
| 2 | Set only in the first segment of a change of width |
| 3 | Set only in its second segment |
| 4 | The edge that changes moves to the left as the road goes on |
| 5 | The change is on the right side, else on the left |
| 6 | Tunnel, dirt track or fork |
| 7 | Three lanes |

The road type of a change of width has both bits 2 and 3 in the map. The reader gives the first segment without bit 3, the second one without bit 2, and the rest without either.

A stage runs start, fork, left or right branch, merge, and then the loop section until the stage ends. Stage 4 has no merge section. A height stream can have its own loop point.

| Stage | Correct branch | Start, branch, merge and loop length in segments |
|---|---|---|
| 1 | Right, a dirt track | 320, 210, 190, 450 |
| 2 | Left | 400, 210, 190, 450 |
| 3 | Left, a dirt track | 400, 210, 192, 444 |
| 4 | Right | 400, 204 left or 202 right, none, 402 |
| 5 | Right | 400, 198, 186, 444 |

### Stage 1

#### Bitmaps

| Set | Bitmaps, nearest first |
|---|---|
| backdrop | 11E00 1:C000 80x24 |
| target-face | 1258A 1:C78A 32x40 |
| target-car | 129C2 1:CBC2 48x31; 12A7C 1:CC7C 40x22; 12AEA 1:CCEA 24x16; 12BDA 1:CDDA 24x9 m; 12C10 1:CE10 24x9 m s |
| traffic-a | 126BC 1:C8BC 48x30; 12770 1:C970 40x22; 127DE 1:C9DE 24x15; 12B1A 1:CD1A 24x8 m; 12B4A 1:CD4A 24x8 m s |
| traffic-b | 1280B 1:CA0B 48x39; 128F5 1:CAF5 40x29; 12986 1:CB86 24x20; 12B7A 1:CD7A 16x12 m; 12BAA 1:CDAA 16x12 m s |
| dust-1 | 12C9A 1:CE9A 16x5 m; 12CAE 1:CEAE 16x4 m; 12CBE 1:CEBE 16x4 m s; 12CCE 1:CECE 16x3 m; 12CDA 1:CEDA 16x3 m s; 12CE6 1:CEE6 8x2 m; 12CEA 1:CEEA 8x2 m s; 12CEE 1:CEEE 8x1 m; 12CF0 1:CEF0 8x1 m s |
| light-obstacle | 12FAC 1:D1AC 16x16; 12FCC 1:D1CC 16x11; 12FE2 1:D1E2 8x9; 12FEB 1:D1EB 8x7 |
| dust-2 | 12CF2 1:CEF2 8x1 m; 12CF4 1:CEF4 8x1 m s |
| heavy-obstacle | 1311C 1:D21C 32x17; 13160 1:D260 24x13; 13187 1:D287 16x9; 13199 1:D299 16x7 m; 131B5 1:D2B5 16x7 m s |
| object4-right-part1 | 135E5 1:D6E5 64x5; 1366D 1:D76D 48x4; 136B1 1:D7B1 32x2; 136D8 1:D7D8 24x2; 138EE 1:D9EE 24x1 m; 13930 1:DA30 24x1 m s |
| object4-right-part2 | 135D5 1:D6D5 16x8; 1388A 1:D98A 16x6 m; 138A2 1:D9A2 16x4 m; 136D4 1:D7D4 8x4; 138DC 1:D9DC 24x3 m; 1391E 1:DA1E 24x3 m s |
| object4-right-part3 | 135AD 1:D6AD 64x5; 13655 1:D755 48x4; 136A5 1:D7A5 32x3; 136CE 1:D7CE 24x2; 138D0 1:D9D0 24x2 m; 13912 1:DA12 24x2 m s |
| object4-right-part4 | 1352D 1:D62D 64x16; 1360D 1:D70D 48x12; 13685 1:D785 32x8; 136B9 1:D7B9 24x7; 138B2 1:D9B2 24x5 m; 138F4 1:D9F4 24x5 m s |
| object4-right-part5 | 136DE 1:D7DE 64x13 m; 137AE 1:D8AE 48x10 m; 13826 1:D926 32x5 m; 1384E 1:D94E 24x4 m; 13866 1:D966 24x3 m; 13878 1:D978 24x3 m s |
| object6-right-part4 | 1325D 1:D35D 32x8; 1327D 1:D37D 24x5; 1328C 1:D38C 24x4; 13298 1:D398 24x4 s; 132A4 1:D3A4 16x4 m; 132B4 1:D3B4 16x4 m s; 132C4 1:D3C4 16x3 m; 132D0 1:D3D0 16x3 m s |
| object7-right-part3 | 1333F 1:D43F 24x13; 13366 1:D466 24x10; 13384 1:D484 24x7; 13399 1:D499 24x7 s; 133AE 1:D4AE 16x5 m; 133C2 1:D4C2 16x5 m s; 133D6 1:D4D6 16x4 m; 133E6 1:D4E6 16x4 m s |
| object8-right | 12D68 1:CF68 32x40; 12E08 1:D008 24x30; 12E62 1:D062 16x20; 12E8A 1:D08A 16x16 m; 12ECA 1:D0CA 16x13 m; 12EFE 1:D0FE 16x13 m s |

#### Data

| Item | DSK offset+length^key | Bank:address | Length | Size | Format |
|---|---|---|---|---|---|
| all | 11E00+1200^2F, 13100+8F0^AA | 1:C000 (5C00) | 1AF0 |  | stage block |
| header | 11EF0+2A^2F | 1:C0F0 (5CF0) | 2A |  | header |
| difficulty | 11F1A+3^2F | 1:C11A (5D1A) | 3 |  | car delay, lane change delay, approach delay |
| target-face-attributes | 1262A+14^2F | 1:C82A (642A) | 14 | 4x5 cells | attribute bytes, row by row |
| ground-colour | 11EF4+2^2F | 1:C0F4 (5CF4) | 2 | 2x1 cells | attribute bytes, row by row |
| obstacles | 12040+6^2F | 1:C240 (5E40) | 6 |  | collision width, size table |
| objects-right | 12046+3F^2F | 1:C246 (5E46) | 3F |  | object table |
| objects-left | 12085+3F^2F | 1:C285 (5E85) | 3F |  | object table |
| target-report | 11F39+B4^2F | 1:C139 (5D39) | B4 |  | chatter blocks |
| arrest-text | 11FED+53^2F | 1:C1ED (5DED) | 53 |  | overlay text |
| map-loop-curvature | 123D4+35^2F | 1:C5D4 (61D4) | 35 |  | stream |
| map-loop-height | 12409+54^2F | 1:C609 (6209) | 54 |  | stream |
| map-loop-lanes | 1245D+1A^2F | 1:C65D (625D) | 1A |  | stream |
| map-loop-right | 12514+76^2F | 1:C714 (6314) | 76 |  | stream |
| map-loop-left | 12494+80^2F | 1:C694 (6294) | 80 |  | stream |
| map-loop-hazards | 12477+1D^2F | 1:C677 (6277) | 1D |  | stream |
| map-start-curvature | 120C4+20^2F | 1:C2C4 (5EC4) | 20 |  | stream |
| map-start-height | 120E4+2B^2F | 1:C2E4 (5EE4) | 2B |  | stream |
| map-start-lanes | 1210F+E^2F | 1:C30F (5F0F) | E |  | stream |
| map-start-right | 12178+5A^2F | 1:C378 (5F78) | 5A |  | stream |
| map-start-left | 1212A+4E^2F | 1:C32A (5F2A) | 4E |  | stream |
| map-start-hazards | 1211D+D^2F | 1:C31D (5F1D) | D |  | stream |
| map-left-curvature | 121D2+14^2F | 1:C3D2 (5FD2) | 14 |  | stream |
| map-left-height | 121E6+1D^2F | 1:C3E6 (5FE6) | 1D |  | stream |
| map-left-lanes | 12203+6^2F | 1:C403 (6003) | 6 |  | stream |
| map-left-right | 12252+36^2F | 1:C452 (6052) | 36 |  | stream |
| map-left-left | 12211+41^2F | 1:C411 (6011) | 41 |  | stream |
| map-left-hazards | 12209+8^2F | 1:C409 (6009) | 8 |  | stream |
| map-right-curvature | 12288+1B^2F | 1:C488 (6088) | 1B |  | stream |
| map-right-height | 122A3+42^2F | 1:C4A3 (60A3) | 42 |  | stream |
| map-right-lanes | 122E5+A^2F | 1:C4E5 (60E5) | A |  | stream |
| map-right-right | 12343+30^2F | 1:C543 (6143) | 30 |  | stream |
| map-right-left | 12309+3A^2F | 1:C509 (6109) | 3A |  | stream |
| map-right-hazards | 122EF+1A^2F | 1:C4EF (60EF) | 1A |  | stream |
| map-merge-curvature | 12373+16^2F | 1:C573 (6173) | 16 |  | stream |
| map-merge-height | 12389+1C^2F | 1:C589 (6189) | 1C |  | stream |
| map-merge-lanes | 123A5+14^2F | 1:C5A5 (61A5) | 14 |  | stream |
| map-merge-right | 123C9+B^2F | 1:C5C9 (61C9) | B |  | stream |
| map-merge-left | 123BE+B^2F | 1:C5BE (61BE) | B |  | stream |
| map-merge-hazards | 123B9+5^2F | 1:C5B9 (61B9) | 5 |  | stream |
| map-setup | 11F1D+E^2F | 1:C11D (5D1D) | E |  | setup |
| map-attract-setup | 11F2B+E^2F | 1:C12B (5D2B) | E |  | setup |

### Stage 2

#### Bitmaps

| Set | Bitmaps, nearest first |
|---|---|
| backdrop | 13A00 1:E000 80x24 |
| target-face | 1424B 1:E84B 32x40 |
| pilot-face | 14B5A 1:F05A 32x40 |
| target-car | 1447D 1:E97D 48x29; 1452B 1:EA2B 32x19; 14577 1:EA77 24x13; 1459E 1:EA9E 16x8 m; 145BE 1:EABE 16x8 m s |
| traffic-a | 14757 1:EC57 48x30; 1480B 1:ED0B 32x22; 14863 1:ED63 24x16; 14717 1:EC17 16x8 m; 14737 1:EC37 16x8 m s |
| traffic-b | 145DE 1:EADE 48x30; 14692 1:EB92 32x22; 146EA 1:EBEA 24x15 |
| light-obstacle | 15539 1:FA39 32x17; 1557D 1:FA7D 24x13; 155A4 1:FAA4 16x9; 155B6 1:FAB6 16x7 m; 155D2 1:FAD2 16x7 m s |
| object4-right-part1 | 14E88 1:F388 64x8; 14F07 1:F407 48x6; 14F48 1:F448 32x4; 14F67 1:F467 24x2; 14FE3 1:F4E3 24x2 m; 14FFD 1:F4FD 24x2 m s |
| object4-right-part2 | 14F6D 1:F46D 56x8; 14FA5 1:F4A5 40x6; 14FC3 1:F4C3 24x4; 14FCF 1:F4CF 16x3; 14FDB 1:F4DB 16x2 m; 14FF5 1:F4F5 16x2 m s |
| object4-right-part3 | 14E18 1:F318 56x8; 14ED4 1:F3D4 32x4; 14F33 1:F433 24x3; 14F5B 1:F45B 16x3; 14FD7 1:F4D7 16x1 m; 14FF1 1:F4F1 16x1 m s |
| object4-right-part4 | 14DF0 1:F2F0 40x8; 14EC8 1:F3C8 24x4; 14F2B 1:F42B 16x4; 14F58 1:F458 8x3; 14FD5 1:F4D5 8x1 m; 14FEF 1:F4EF 8x1 m s |
| object5-right-part1 | 15268 1:F768 40x4; 152E8 1:F7E8 24x4; 15338 1:F838 16x2; 1535C 1:F85C 16x2; 153AA 1:F8AA 16x1 m; 153DE 1:F8DE 16x1 m s |
| object5-right-part2 | 15374 1:F874 8x3 m; 15386 1:F886 8x2 m; 15392 1:F892 8x2 m; 1539E 1:F89E 8x2 m; 153AE 1:F8AE 16x1 m; 153E2 1:F8E2 16x1 m s |
| object5-right-part4 | 1537A 1:F87A 8x3 m; 1538A 1:F88A 8x2 m; 15396 1:F896 8x2 m; 153A2 1:F8A2 8x2 m; 153B2 1:F8B2 16x2 m; 153E6 1:F8E6 16x2 m s |
| object5-right-part5 | 15380 1:F880 8x3 m; 1538E 1:F88E 8x2 m; 1539A 1:F89A 8x2 m; 153A6 1:F8A6 8x2 m; 153BA 1:F8BA 16x1 m; 153EE 1:F8EE 16x1 m s |
| object5-right-part7 | 1527C 1:F77C 32x11; 152F4 1:F7F4 24x4; 1533C 1:F83C 16x5; 15360 1:F860 16x4; 153BE 1:F8BE 16x3 m; 153F2 1:F8F2 16x3 m s |
| object5-right-part8 | 152A8 1:F7A8 40x8; 15300 1:F800 32x11; 15346 1:F846 24x4; 15368 1:F868 16x4; 153CA 1:F8CA 16x3 m; 153FE 1:F8FE 16x3 m s |
| object5-right-part9 | 152D0 1:F7D0 32x6; 1532C 1:F82C 24x4; 15354 1:F854 16x4; 15370 1:F870 16x2; 153D6 1:F8D6 16x2 m; 1540A 1:F90A 16x2 m s |
| object7-right-part4 | 1547B 1:F97B 40x8; 154A3 1:F9A3 32x6; 154BB 1:F9BB 24x4; 154C7 1:F9C7 24x4 s; 154D3 1:F9D3 24x3 m; 154E5 1:F9E5 24x3 m s; 154F7 1:F9F7 16x2 m; 15503 1:FA03 16x2 m s |
| object4-left-part2 | 14E50 1:F350 56x8; 14EE9 1:F3E9 40x6; 14F3C 1:F43C 24x4; 14F61 1:F461 16x3 |
| helicopter1-part1 | 14A16 1:EF16 24x10 m |
| helicopter1-part2 | 1497C 1:EE7C 24x7 |
| helicopter1-part3 | 1490C 1:EE0C 56x16 |
| helicopter1-part4 | 14A52 1:EF52 16x3 m |
| helicopter1-part5 | 14A5E 1:EF5E 8x7 m |
| helicopter1-shadow | 14A92 1:EF92 40x10 m |
| helicopter2-part2 | 14A01 1:EF01 24x7 |
| helicopter2-part3 | 14991 1:EE91 56x16 |
| helicopter2-part4 | 14A6C 1:EF6C 8x5 m |
| helicopter2-part5 | 14A76 1:EF76 16x7 m |
| helicopter2-shadow | 14AF6 1:EFF6 40x10 m |

#### Data

| Item | DSK offset+length^key | Bank:address | Length | Size | Format |
|---|---|---|---|---|---|
| all | 13A00+900^AA, 14400+11F0^AB | 1:E000 (5C00) | 1AF0 |  | stage block |
| header | 13AF0+2A^AA | 1:E0F0 (5CF0) | 2A |  | header |
| difficulty | 13B1A+3^AA | 1:E11A (5D1A) | 3 |  | car delay, lane change delay, approach delay |
| target-face-attributes | 142EB+14^AA | 1:E8EB (64EB) | 14 | 4x5 cells | attribute bytes, row by row |
| pilot-face-attributes | 14BFA+14^AB | 1:F0FA (6CFA) | 14 | 4x5 cells | attribute bytes, row by row |
| ground-colour | 13AF4+2^AA | 1:E0F4 (5CF4) | 2 | 2x1 cells | attribute bytes, row by row |
| obstacles | 13C24+6^AA | 1:E224 (5E24) | 6 |  | collision width, size table |
| objects-right | 13C2A+31^AA | 1:E22A (5E2A) | 31 |  | object table |
| objects-left | 13C5B+31^AA | 1:E25B (5E5B) | 31 |  | object table |
| helicopter1 | 14893+C^AB | 1:ED93 (6993) | C |  | helicopter frame |
| helicopter2 | 1489F+C^AB | 1:ED9F (699F) | C |  | helicopter frame |
| target-report | 13B39+A4^AA | 1:E139 (5D39) | A4 |  | chatter blocks |
| arrest-text | 13BDD+47^AA | 1:E1DD (5DDD) | 47 |  | overlay text |
| map-loop-curvature | 14074+28^AA | 1:E674 (6274) | 28 |  | stream |
| map-loop-height | 1409C+44^AA | 1:E69C (629C) | 44 |  | stream |
| map-loop-lanes | 140E0+10^AA | 1:E6E0 (62E0) | 10 |  | stream |
| map-loop-right | 1419B+B0^AA | 1:E79B (639B) | B0 |  | stream |
| map-loop-left | 14113+88^AA | 1:E713 (6313) | 88 |  | stream |
| map-loop-hazards | 140F0+23^AA | 1:E6F0 (62F0) | 23 |  | stream |
| map-start-curvature | 13C8C+24^AA | 1:E28C (5E8C) | 24 |  | stream |
| map-start-height | 13CB0+36^AA | 1:E2B0 (5EB0) | 36 |  | stream |
| map-start-lanes | 13CE6+16^AA | 1:E2E6 (5EE6) | 16 |  | stream |
| map-start-right | 13DC2+77^AA | 1:E3C2 (5FC2) | 77 |  | stream |
| map-start-left | 13D30+92^AA | 1:E330 (5F30) | 92 |  | stream |
| map-start-hazards | 13CFC+34^AA | 1:E2FC (5EFC) | 34 |  | stream |
| map-left-curvature | 13E39+16^AA | 1:E439 (6039) | 16 |  | stream |
| map-left-height | 13E4F+25^AA | 1:E44F (604F) | 25 |  | stream |
| map-left-lanes | 13E74+14^AA | 1:E474 (6074) | 14 |  | stream |
| map-left-right | 13EF9+43^AA | 1:E4F9 (60F9) | 43 |  | stream |
| map-left-left | 13EA8+51^AA | 1:E4A8 (60A8) | 51 |  | stream |
| map-left-hazards | 13E88+20^AA | 1:E488 (6088) | 20 |  | stream |
| map-right-curvature | 13F3C+13^AA | 1:E53C (613C) | 13 |  | stream |
| map-right-height | 13F4F+12^AA | 1:E54F (614F) | 12 |  | stream |
| map-right-lanes | 13F61+1A^AA | 1:E561 (6161) | 1A |  | stream |
| map-right-right | 13FD0+3B^AA | 1:E5D0 (61D0) | 3B |  | stream |
| map-right-left | 13F92+3E^AA | 1:E592 (6192) | 3E |  | stream |
| map-right-hazards | 13F7B+17^AA | 1:E57B (617B) | 17 |  | stream |
| map-merge-curvature | 1400B+13^AA | 1:E60B (620B) | 13 |  | stream |
| map-merge-height | 1401E+11^AA | 1:E61E (621E) | 11 |  | stream |
| map-merge-lanes | 1402F+14^AA | 1:E62F (622F) | 14 |  | stream |
| map-merge-right | 14068+C^AA | 1:E668 (6268) | C |  | stream |
| map-merge-left | 14048+20^AA | 1:E648 (6248) | 20 |  | stream |
| map-merge-hazards | 14043+5^AA | 1:E643 (6243) | 5 |  | stream |
| map-setup | 13B1D+E^AA | 1:E11D (5D1D) | E |  | setup |
| map-attract-setup | 13B2B+E^AA | 1:E12B (5D2B) | E |  | setup |

### Stage 3

#### Bitmaps

| Set | Bitmaps, nearest first |
|---|---|
| backdrop | 15700 6:C000 80x24 |
| target-face | 15F2C 6:C82C 32x40 |
| target-car | 1605E 6:C95E 48x30; 16112 6:CA12 32x20; 16162 6:CA62 24x13; 16189 6:CA89 16x8 m; 161A9 6:CAA9 16x8 m s |
| traffic-a | 1632D 6:CC2D 48x31; 163E7 6:CCE7 40x22; 16455 6:CD55 24x16; 16485 6:CD85 24x9 m; 164BB 6:CDBB 24x9 m s |
| traffic-b | 161C9 6:CAC9 48x29; 16277 6:CB77 32x19; 162C3 6:CBC3 24x14; 162ED 6:CBED 16x8 m; 1630D 6:CC0D 16x8 m s |
| dust-1 | 16545 6:CE45 16x5 m; 16559 6:CE59 16x4 m; 16569 6:CE69 16x4 m s; 16579 6:CE79 16x3 m; 16585 6:CE85 16x3 m s; 16591 6:CE91 8x2 m; 16595 6:CE95 8x2 m s; 16599 6:CE99 8x1 m; 1659B 6:CE9B 8x1 m s |
| light-obstacle | 16E79 6:D679 16x16; 16E99 6:D699 16x11; 16EAF 6:D6AF 8x9; 16EB8 6:D6B8 8x7 |
| dust-2 | 1659D 6:CE9D 8x1 m; 1659F 6:CE9F 8x1 m s |
| heavy-obstacle | 16EE9 6:D6E9 32x17; 16F2D 6:D72D 24x13; 16F54 6:D754 16x9; 16F66 6:D766 16x7 m; 16F82 6:D782 16x7 m s |
| object2-right-part1 | 16C67 6:D467 32x16; 16D76 6:D576 24x12; 16E04 6:D604 16x8; 16E3D 6:D63D 8x4 |
| object2-right-part2 | 16CA7 6:D4A7 32x24; 16D9A 6:D59A 24x18; 16E14 6:D614 16x12; 16E41 6:D641 8x6 |
| object4-right-part1 | 1666B 6:CF6B 64x32; 167AB 6:D0AB 48x25; 1687D 6:D17D 40x20; 16A0E 6:D20E 32x14; 16A62 6:D262 24x11; 16A95 6:D295 16x8 |
| object4-right-part2 | 1676B 6:D06B 64x8; 16841 6:D141 48x6; 168E1 6:D1E1 40x5; 16A46 6:D246 32x4; 16A83 6:D283 24x4; 16AA5 6:D2A5 16x3 |
| object4-right-part3 | 16865 6:D165 48x4; 168FA 6:D1FA 40x4; 16A56 6:D256 32x3; 16A8F 6:D28F 24x2; 16AAB 6:D2AB 16x2 |
| object5-right-part3 | 17001 6:D801 24x27; 17052 6:D852 16x20; 1707A 6:D87A 24x15 m; 170D4 6:D8D4 24x15 m s; 1712E 6:D92E 16x12 m; 1715E 6:D95E 16x12 m s; 1718E 6:D98E 16x9 m; 171B2 6:D9B2 16x9 m s |
| object6-right-part3 | 17239 6:DA39 24x13; 17260 6:DA60 24x10; 1727E 6:DA7E 24x7; 17293 6:DA93 24x7 s; 172A8 6:DAA8 16x5 m; 172BC 6:DABC 16x5 m s; 172D0 6:DAD0 16x4 m; 172E0 6:DAE0 16x4 m s |
| object2-left-part1 | 16BAF 6:D3AF 32x16; 16D07 6:D507 24x12; 16DD0 6:D5D0 16x8; 16E2C 6:D62C 8x4 |
| object2-left-part2 | 16BEF 6:D3EF 32x24; 16D2B 6:D52B 24x18; 16DE0 6:D5E0 16x12; 16E30 6:D630 8x6 |

#### Data

| Item | DSK offset+length^key | Bank:address | Length | Size | Format |
|---|---|---|---|---|---|
| all | 15700+1200^2F, 16A00+8F0^AA | 6:C000 (5C00) | 1AF0 |  | stage block |
| header | 157F0+2A^2F | 6:C0F0 (5CF0) | 2A |  | header |
| difficulty | 1581A+3^2F | 6:C11A (5D1A) | 3 |  | car delay, lane change delay, approach delay |
| target-face-attributes | 15FCC+14^2F | 6:C8CC (64CC) | 14 | 4x5 cells | attribute bytes, row by row |
| ground-colour | 157F4+2^2F | 6:C0F4 (5CF4) | 2 | 2x1 cells | attribute bytes, row by row |
| obstacles | 1592E+6^2F | 6:C22E (5E2E) | 6 |  | collision width, size table |
| objects-right | 15934+2A^2F | 6:C234 (5E34) | 2A |  | object table |
| objects-left | 1595E+2A^2F | 6:C25E (5E5E) | 2A |  | object table |
| target-report | 15839+AF^2F | 6:C139 (5D39) | AF |  | chatter blocks |
| arrest-text | 158E8+46^2F | 6:C1E8 (5DE8) | 46 |  | overlay text |
| map-loop-curvature | 15D77+26^2F | 6:C677 (6277) | 26 |  | stream |
| map-loop-height | 15D9D+3F^2F | 6:C69D (629D) | 3F |  | stream |
| map-loop-lanes | 15DDC+20^2F | 6:C6DC (62DC) | 20 |  | stream |
| map-loop-right | 15EAD+7F^2F | 6:C7AD (63AD) | 7F |  | stream |
| map-loop-left | 15E1F+8E^2F | 6:C71F (631F) | 8E |  | stream |
| map-loop-hazards | 15DFC+23^2F | 6:C6FC (62FC) | 23 |  | stream |
| map-start-curvature | 15988+24^2F | 6:C288 (5E88) | 24 |  | stream |
| map-start-height | 159AC+21^2F | 6:C2AC (5EAC) | 21 |  | stream |
| map-start-lanes | 159CD+E^2F | 6:C2CD (5ECD) | E |  | stream |
| map-start-right | 15A6C+88^2F | 6:C36C (5F6C) | 88 |  | stream |
| map-start-left | 159E8+84^2F | 6:C2E8 (5EE8) | 84 |  | stream |
| map-start-hazards | 159DB+D^2F | 6:C2DB (5EDB) | D |  | stream |
| map-left-curvature | 15AF4+15^2F | 6:C3F4 (5FF4) | 15 |  | stream |
| map-left-height | 15B09+42^2F | 6:C409 (6009) | 42 |  | stream |
| map-left-lanes | 15B4B+A^2F | 6:C44B (604B) | A |  | stream |
| map-left-right | 15BA9+2F^2F | 6:C4A9 (60A9) | 2F |  | stream |
| map-left-left | 15B6F+3A^2F | 6:C46F (606F) | 3A |  | stream |
| map-left-hazards | 15B55+1A^2F | 6:C455 (6055) | 1A |  | stream |
| map-right-curvature | 15BD8+17^2F | 6:C4D8 (60D8) | 17 |  | stream |
| map-right-height | 15BEF+15^2F | 6:C4EF (60EF) | 15 |  | stream |
| map-right-lanes | 15C04+C^2F | 6:C504 (6104) | C |  | stream |
| map-right-right | 15C4B+3F^2F | 6:C54B (614B) | 3F |  | stream |
| map-right-left | 15C18+33^2F | 6:C518 (6118) | 33 |  | stream |
| map-right-hazards | 15C10+8^2F | 6:C510 (6110) | 8 |  | stream |
| map-merge-curvature | 15C8A+16^2F | 6:C58A (618A) | 16 |  | stream |
| map-merge-height | 15CA0+16^2F | 6:C5A0 (61A0) | 16 |  | stream |
| map-merge-lanes | 15CB6+E^2F | 6:C5B6 (61B6) | E |  | stream |
| map-merge-right | 15D20+57^2F | 6:C620 (6220) | 57 |  | stream |
| map-merge-left | 15CC9+57^2F | 6:C5C9 (61C9) | 57 |  | stream |
| map-merge-hazards | 15CC4+5^2F | 6:C5C4 (61C4) | 5 |  | stream |
| map-setup | 1581D+E^2F | 6:C11D (5D1D) | E |  | setup |
| map-attract-setup | 1582B+E^2F | 6:C12B (5D2B) | E |  | setup |

### Stage 4

#### Bitmaps

| Set | Bitmaps, nearest first |
|---|---|
| backdrop | 17300 6:E000 80x24 |
| target-face | 17A3E 6:E73E 32x40 |
| pilot-face | 18335 6:EF35 32x40 |
| target-car | 17B70 6:E870 48x30; 17D24 6:E924 32x22; 17D7C 6:E97C 16x12; 17D94 6:E994 16x8 m |
| traffic-a | 17F0D 6:EB0D 48x29; 17FBB 6:EBBB 32x19; 18007 6:EC07 24x13; 1802E 6:EC2E 16x8 m |
| traffic-b | 17DD4 6:E9D4 48x30; 17E88 6:EA88 32x22; 17EE0 6:EAE0 24x15; 17DB4 6:E9B4 16x8 m s |
| light-obstacle | 18902 6:F502 24x21; 18941 6:F541 16x16; 18961 6:F561 16x11 m; 1898D 6:F58D 16x11 m s; 189B9 6:F5B9 16x9 m; 189DD 6:F5DD 16x9 m s; 18A01 6:F601 8x5 m; 18A0B 6:F60B 8x5 m s |
| heavy-obstacle | 18A3F 6:F63F 32x17; 18A83 6:F683 24x13; 18AAA 6:F6AA 16x9; 18ABC 6:F6BC 16x7 m; 18AD8 6:F6D8 16x7 m s |
| object4-right-part1 | 18558 6:F158 56x4; 1859C 6:F19C 40x3; 185BA 6:F1BA 24x2; 185C6 6:F1C6 16x2; 1863A 6:F23A 16x2 m; 18652 6:F252 16x2 m s |
| object4-right-part2 | 18530 6:F130 40x8; 185CA 6:F1CA 40x6 m; 18606 6:F206 24x4 m; 1861E 6:F21E 16x3 m; 18632 6:F232 16x2 m; 1864A 6:F24A 16x2 m s |
| object4-right-part3 | 184EA 6:F0EA 56x10; 18574 6:F174 40x8; 185AB 6:F1AB 24x5; 185C0 6:F1C0 16x3; 1862A 6:F22A 16x2 m; 18642 6:F242 16x2 m s |
| object6-right-part1 | 1879A 6:F39A 48x12; 18820 6:F420 32x12; 1885F 6:F45F 24x5; 18881 6:F481 16x3; 18890 6:F490 24x1 m; 188B4 6:F4B4 24x1 m s |
| object6-right-part2 | 187E2 6:F3E2 40x5; 18850 6:F450 24x3; 1886E 6:F46E 24x3; 18887 6:F487 16x2; 18896 6:F496 24x2 m; 188BA 6:F4BA 24x2 m s |
| object6-right-part3 | 187FB 6:F3FB 32x4; 18859 6:F459 16x2; 18877 6:F477 16x4; 1888B 6:F48B 16x1; 188A2 6:F4A2 24x1 m; 188C6 6:F4C6 24x1 m s |
| object6-right-part4 | 1880B 6:F40B 24x7; 1885D 6:F45D 8x2; 1887F 6:F47F 8x2; 1888D 6:F48D 8x3; 188A8 6:F4A8 24x2 m; 188CC 6:F4CC 24x2 m s |
| object7-right-part4 | 18B80 6:F780 32x8; 18BA0 6:F7A0 24x5; 18BAF 6:F7AF 24x4; 18BBB 6:F7BB 24x4 s; 18BC7 6:F7C7 16x4 m; 18BD7 6:F7D7 16x4 m s; 18BE7 6:F7E7 16x3 m; 18BF3 6:F7F3 16x3 m s |
| object8-right | 18C71 6:F871 32x40; 18D11 6:F911 24x30; 18D6B 6:F96B 16x20; 18D93 6:F993 16x16 m; 18DD3 6:F9D3 16x13 m; 18E07 6:FA07 16x13 m s |
| helicopter1-part1 | 181F1 6:EDF1 24x10 m |
| helicopter1-part2 | 18157 6:ED57 24x7 |
| helicopter1-part3 | 180E7 6:ECE7 56x16 |
| helicopter1-part4 | 1822D 6:EE2D 16x3 m |
| helicopter1-part5 | 18239 6:EE39 8x7 m |
| helicopter1-shadow | 1826D 6:EE6D 40x10 m |
| helicopter2-part2 | 181DC 6:EDDC 24x7 |
| helicopter2-part3 | 1816C 6:ED6C 56x16 |
| helicopter2-part4 | 18247 6:EE47 8x5 m |
| helicopter2-part5 | 18251 6:EE51 16x7 m |
| helicopter2-shadow | 182D1 6:EED1 40x10 m |

#### Data

| Item | DSK offset+length^key | Bank:address | Length | Size | Format |
|---|---|---|---|---|---|
| all | 17300+900^AA, 17D00+11F0^AB | 6:E000 (5C00) | 1AF0 |  | stage block |
| header | 173F0+2A^AA | 6:E0F0 (5CF0) | 2A |  | header |
| difficulty | 1741A+3^AA | 6:E11A (5D1A) | 3 |  | car delay, lane change delay, approach delay |
| target-face-attributes | 17ADE+14^AA | 6:E7DE (63DE) | 14 | 4x5 cells | attribute bytes, row by row |
| pilot-face-attributes | 183D5+14^AB | 6:EFD5 (6BD5) | 14 | 4x5 cells | attribute bytes, row by row |
| ground-colour | 173F4+2^AA | 6:E0F4 (5CF4) | 2 | 2x1 cells | attribute bytes, row by row |
| obstacles | 17518+6^AA | 6:E218 (5E18) | 6 |  | collision width, size table |
| objects-right | 1751E+3F^AA | 6:E21E (5E1E) | 3F |  | object table |
| objects-left | 1755D+3F^AA | 6:E25D (5E5D) | 3F |  | object table |
| helicopter1 | 1806E+C^AB | 6:EC6E (686E) | C |  | helicopter frame |
| helicopter2 | 1807A+C^AB | 6:EC7A (687A) | C |  | helicopter frame |
| target-report | 17439+9C^AA | 6:E139 (5D39) | 9C |  | chatter blocks |
| arrest-text | 174D5+43^AA | 6:E1D5 (5DD5) | 43 |  | overlay text |
| map-loop-curvature | 17877+23^AA | 6:E577 (6177) | 23 |  | stream |
| map-loop-height | 1789A+39^AA | 6:E59A (619A) | 39 |  | stream |
| map-loop-lanes | 178D3+28^AA | 6:E5D3 (61D3) | 28 |  | stream |
| map-loop-right | 179B7+87^AA | 6:E6B7 (62B7) | 87 |  | stream |
| map-loop-left | 17924+93^AA | 6:E624 (6224) | 93 |  | stream |
| map-loop-hazards | 178FB+29^AA | 6:E5FB (61FB) | 29 |  | stream |
| map-start-curvature | 1759C+28^AA | 6:E29C (5E9C) | 28 |  | stream |
| map-start-height | 175C4+40^AA | 6:E2C4 (5EC4) | 40 |  | stream |
| map-start-lanes | 17604+A^AA | 6:E304 (5F04) | A |  | stream |
| map-start-right | 176CE+74^AA | 6:E3CE (5FCE) | 74 |  | stream |
| map-start-left | 17636+98^AA | 6:E336 (5F36) | 98 |  | stream |
| map-start-hazards | 1760E+28^AA | 6:E30E (5F0E) | 28 |  | stream |
| map-left-curvature | 17742+18^AA | 6:E442 (6042) | 18 |  | stream |
| map-left-height | 1775A+12^AA | 6:E45A (605A) | 12 |  | stream |
| map-left-lanes | 1776C+14^AA | 6:E46C (606C) | 14 |  | stream |
| map-left-right | 177B4+10^AA | 6:E4B4 (60B4) | 10 |  | stream |
| map-left-left | 1778B+29^AA | 6:E48B (608B) | 29 |  | stream |
| map-left-hazards | 17780+B^AA | 6:E480 (6080) | B |  | stream |
| map-right-curvature | 177C4+16^AA | 6:E4C4 (60C4) | 16 |  | stream |
| map-right-height | 177DA+12^AA | 6:E4DA (60DA) | 12 |  | stream |
| map-right-lanes | 177EC+14^AA | 6:E4EC (60EC) | 14 |  | stream |
| map-right-right | 1784D+2A^AA | 6:E54D (614D) | 2A |  | stream |
| map-right-left | 1780B+42^AA | 6:E50B (610B) | 42 |  | stream |
| map-right-hazards | 17800+B^AA | 6:E500 (6100) | B |  | stream |
| map-setup | 1741D+E^AA | 6:E11D (5D1D) | E |  | setup |
| map-attract-setup | 1742B+E^AA | 6:E12B (5D2B) | E |  | setup |

### Stage 5

#### Bitmaps

| Set | Bitmaps, nearest first |
|---|---|
| backdrop | 19000 7:C000 80x24 |
| target-face | 1982E 7:C82E 32x40 |
| target-car | 19960 7:C960 48x30; 19A14 7:CA14 40x22; 19A82 7:CA82 24x15; 19AAF 7:CAAF 24x8 m; 19ADF 7:CADF 24x8 m s |
| traffic-a | 19D26 7:CD26 48x30; 19DDA 7:CDDA 32x20; 19E2A 7:CE2A 24x13; 19E51 7:CE51 16x8 m; 19E71 7:CE71 16x8 m s |
| traffic-b | 19B0F 7:CB0F 48x39; 19BF9 7:CBF9 40x29; 19C8A 7:CC8A 24x20; 19CC6 7:CCC6 16x12 m; 19CF6 7:CCF6 16x12 m s |
| light-obstacle | 1A74A 7:D64A 32x17; 1A78E 7:D68E 24x13; 1A7B5 7:D6B5 16x9; 1A7C7 7:D6C7 16x7 m; 1A7E3 7:D6E3 16x7 m s |
| object2-right-part1 | 1A538 7:D438 32x16; 1A647 7:D547 24x12; 1A6D5 7:D5D5 16x8; 1A70E 7:D60E 8x4 |
| object2-right-part2 | 1A578 7:D478 32x24; 1A66B 7:D56B 24x18; 1A6E5 7:D5E5 16x12; 1A712 7:D612 8x6 |
| object4-right-part1 | 1A91C 7:D81C 24x4; 1A956 7:D856 16x3; 1A964 7:D864 8x2; 1A9A2 7:D8A2 16x2 m; 1A9BA 7:D8BA 16x2 m s |
| object4-right-part2 | 1A972 7:D872 16x3 m; 1A95C 7:D85C 8x2; 1A966 7:D866 8x2; 1A9AA 7:D8AA 8x2 m; 1A9C2 7:D8C2 8x2 m s |
| object4-right-part3 | 1A928 7:D828 24x13; 1A97E 7:D87E 16x9 m; 1A96C 7:D86C 8x5 |
| object4-right-part4 | 1A94F 7:D84F 8x7; 1A95E 7:D85E 8x6; 1A970 7:D870 8x2; 1A9AE 7:D8AE 8x6 m; 1A9C6 7:D8C6 8x6 m s |
| object5-right-part4 | 1AA3B 7:D93B 40x8; 1AA63 7:D963 32x6; 1AA7B 7:D97B 24x4; 1AA87 7:D987 24x4 s; 1AA93 7:D993 24x3 m; 1AAA5 7:D9A5 24x3 m s; 1AAB7 7:D9B7 16x2 m; 1AAC3 7:D9C3 16x2 m s |
| object6-right-part1 | 1A10B 7:D10B 64x8; 1A18A 7:D18A 48x6; 1A1CB 7:D1CB 32x4; 1A1EA 7:D1EA 24x2; 1A366 7:D266 24x2 m; 1A380 7:D280 24x2 m s |
| object6-right-part2 | 1A1F0 7:D1F0 56x8; 1A328 7:D228 40x6; 1A346 7:D246 24x4; 1A352 7:D252 16x3; 1A35E 7:D25E 16x2 m; 1A378 7:D278 16x2 m s |
| object6-right-part3 | 1A09B 7:D09B 56x8; 1A157 7:D157 32x4; 1A1B6 7:D1B6 24x3; 1A1DE 7:D1DE 16x3; 1A35A 7:D25A 16x1 m; 1A374 7:D274 16x1 m s |
| object6-right-part4 | 1A073 7:D073 40x8; 1A14B 7:D14B 24x4; 1A1AE 7:D1AE 16x4; 1A1DB 7:D1DB 8x3; 1A358 7:D258 8x1 m; 1A372 7:D272 8x1 m s |
| object7-right-part3 | 1AB32 7:DA32 24x13; 1AB59 7:DA59 24x10; 1AB77 7:DA77 24x7; 1AB8C 7:DA8C 24x7 s; 1ABA1 7:DAA1 16x5 m; 1ABB5 7:DAB5 16x5 m s; 1ABC9 7:DAC9 16x4 m; 1ABD9 7:DAD9 16x4 m s |
| object2-left-part1 | 1A480 7:D380 32x16; 1A5D8 7:D4D8 24x12; 1A6A1 7:D5A1 16x8; 1A6FD 7:D5FD 8x4 |
| object2-left-part2 | 1A4C0 7:D3C0 32x24; 1A5FC 7:D4FC 24x18; 1A6B1 7:D5B1 16x12; 1A701 7:D601 8x6 |
| object6-left-part2 | 1A0D3 7:D0D3 56x8; 1A16C 7:D16C 40x6; 1A1BF 7:D1BF 24x4; 1A1E4 7:D1E4 16x3 |

#### Data

| Item | DSK offset+length^key | Bank:address | Length | Size | Format |
|---|---|---|---|---|---|
| all | 19000+1200^2F, 1A300+8F0^AA | 7:C000 (5C00) | 1AF0 |  | stage block |
| header | 190F0+2A^2F | 7:C0F0 (5CF0) | 2A |  | header |
| difficulty | 1911A+3^2F | 7:C11A (5D1A) | 3 |  | car delay, lane change delay, approach delay |
| target-face-attributes | 198CE+14^2F | 7:C8CE (64CE) | 14 | 4x5 cells | attribute bytes, row by row |
| ground-colour | 190F4+2^2F | 7:C0F4 (5CF4) | 2 | 2x1 cells | attribute bytes, row by row |
| obstacles | 19239+6^2F | 7:C239 (5E39) | 6 |  | collision width, size table |
| objects-right | 1923F+31^2F | 7:C23F (5E3F) | 31 |  | object table |
| objects-left | 19270+31^2F | 7:C270 (5E70) | 31 |  | object table |
| target-report | 19139+AD^2F | 7:C139 (5D39) | AD |  | chatter blocks |
| arrest-text | 191E6+53^2F | 7:C1E6 (5DE6) | 53 |  | overlay text |
| map-loop-curvature | 1965C+28^2F | 7:C65C (625C) | 28 |  | stream |
| map-loop-height | 19684+37^2F | 7:C684 (6284) | 37 |  | stream |
| map-loop-lanes | 196BB+16^2F | 7:C6BB (62BB) | 16 |  | stream |
| map-loop-right | 197A5+89^2F | 7:C7A5 (63A5) | 89 |  | stream |
| map-loop-left | 196EE+B7^2F | 7:C6EE (62EE) | B7 |  | stream |
| map-loop-hazards | 196D1+1D^2F | 7:C6D1 (62D1) | 1D |  | stream |
| map-start-curvature | 192A1+28^2F | 7:C2A1 (5EA1) | 28 |  | stream |
| map-start-height | 192C9+32^2F | 7:C2C9 (5EC9) | 32 |  | stream |
| map-start-lanes | 192FB+12^2F | 7:C2FB (5EFB) | 12 |  | stream |
| map-start-right | 193D2+83^2F | 7:C3D2 (5FD2) | 83 |  | stream |
| map-start-left | 1932C+A6^2F | 7:C32C (5F2C) | A6 |  | stream |
| map-start-hazards | 1930D+1F^2F | 7:C30D (5F0D) | 1F |  | stream |
| map-left-curvature | 19513+13^2F | 7:C513 (6113) | 13 |  | stream |
| map-left-height | 19526+18^2F | 7:C526 (6126) | 18 |  | stream |
| map-left-lanes | 1953E+14^2F | 7:C53E (613E) | 14 |  | stream |
| map-left-right | 195A3+40^2F | 7:C5A3 (61A3) | 40 |  | stream |
| map-left-left | 19560+43^2F | 7:C560 (6160) | 43 |  | stream |
| map-left-hazards | 19552+E^2F | 7:C552 (6152) | E |  | stream |
| map-right-curvature | 19455+13^2F | 7:C455 (6055) | 13 |  | stream |
| map-right-height | 19468+12^2F | 7:C468 (6068) | 12 |  | stream |
| map-right-lanes | 1947A+18^2F | 7:C47A (607A) | 18 |  | stream |
| map-right-right | 194DD+36^2F | 7:C4DD (60DD) | 36 |  | stream |
| map-right-left | 1949A+43^2F | 7:C49A (609A) | 43 |  | stream |
| map-right-hazards | 19492+8^2F | 7:C492 (6092) | 8 |  | stream |
| map-merge-curvature | 195E3+15^2F | 7:C5E3 (61E3) | 15 |  | stream |
| map-merge-height | 195F8+1C^2F | 7:C5F8 (61F8) | 1C |  | stream |
| map-merge-lanes | 19614+14^2F | 7:C614 (6214) | 14 |  | stream |
| map-merge-right | 19651+B^2F | 7:C651 (6251) | B |  | stream |
| map-merge-left | 1962D+24^2F | 7:C62D (622D) | 24 |  | stream |
| map-merge-hazards | 19628+5^2F | 7:C628 (6228) | 5 |  | stream |
| map-setup | 1911D+E^2F | 7:C11D (5D1D) | E |  | setup |
| map-attract-setup | 1912B+E^2F | 7:C12B (5D2B) | E |  | setup |

## Title screen

| Item | DSK offset+length^key | Bank:address | Length | Size | Format |
|---|---|---|---|---|---|
| image-table | 1DC96+1CC^AA | 3:D296 | 1CC |  | rows / 2, width code, address |
| speed-curve | 1DC72+24^AA | 3:D272 | 24 |  | bytes |
| text-and-scenes | 1D550+5B0^2F, 1DC00+72^AA | 3:CC50 | 622 |  | title scenes |
| high-score-text | 1CCAF+1EF^2F | 3:C3AF | 1EF |  | positioned text |
| menu-text | 20829+16E^55 | 3:FC29 | 16E |  | positioned text |
| key-names | 20B95+6B^55 | 3:FF95 | 6B |  | strings |

| Set | Bitmaps, nearest first |
|---|---|
| image0 | 1DE62 3:D462 32x28 |
| image1 | 1DED2 3:D4D2 32x28 |
| image2 | 1DF42 3:D542 32x28 |
| image3 | 1DFB2 3:D5B2 40x28 |
| image4 | 1E03E 3:D63E 32x28 |
| image5 | 1E0AE 3:D6AE 32x28 |
| image6 | 1E11E 3:D71E 40x28 |
| image7 | 1E1AA 3:D7AA 40x28 |
| image8 | 1E236 3:D836 24x28 |
| image9 | 1E28A 3:D88A 24x28 |
| image10 | 1E2DE 3:D8DE 32x28 |
| image11 | 1E34E 3:D94E 32x28 |
| image12 | 1E3BE 3:D9BE 32x28 |
| image13 | 1E42E 3:DA2E 32x28 |
| image14 | 1E49E 3:DA9E 32x28 |
| image15 | 1E50E 3:DB0E 40x28 |
| image16 | 1E59A 3:DB9A 32x28 |
| image17 | 1E60A 3:DC0A 32x28 |
| image18 | 1E67A 3:DC7A 32x28 |
| image19 | 1E6EA 3:DCEA 32x28 |
| image20 | 1E75A 3:DD5A 32x32 |
| image21 | 1E7DA 3:DDDA 32x32 |
| image22 | 1E85A 3:DE5A 32x32 |
| image23 | 1E8DA 3:DEDA 40x32 |
| image24 | 1E97A 3:DF7A 16x8 |
| image25 | 1E98A 3:DF8A 16x8 |
| image26 | 1E99A 3:DF9A 16x8 |
| image27 | 1E9AA 3:DFAA 16x8 |
| image28 | 1E9BA 3:DFBA 24x26 |
| image29 | 1EA08 3:E008 32x20 |
| image30 | 1EA58 3:E058 32x18 |
| image31 | 1EAA0 3:E0A0 24x20 |
| image32 | 1EADC 3:E0DC 24x20 |
| image33 | 1EB18 3:E118 32x20 |
| image34 | 1EB68 3:E168 32x20 |
| image35 | 1EBB8 3:E1B8 16x14 |
| image36 | 1EBD4 3:E1D4 16x14 |
| image37 | 1EBF0 3:E1F0 16x14 |
| image38 | 1EC0C 3:E20C 24x14 |
| image39 | 1EC36 3:E236 8x8 |
| image40 | 1EC3E 3:E23E 16x8 |
| image41 | 1EC4E 3:E24E 16x8 |
| image42 | 1EC5E 3:E25E 16x8 |
| image43 | 1EC6E 3:E26E 24x20 |
| image44 | 1ECAA 3:E2AA 24x20 |
| image45 | 1ECE6 3:E2E6 32x20 |
| image46 | 1ED36 3:E336 32x20 |
| image47 | 1ED86 3:E386 16x14 |
| image48 | 1EDA2 3:E3A2 16x14 |
| image49 | 1EDBE 3:E3BE 24x14 |
| image50 | 1EDE8 3:E3E8 24x14 |
| image51 | 1EF12 3:E412 8x8 |
| image52 | 1EF1A 3:E41A 16x8 |
| image53 | 1EF2A 3:E42A 16x8 |
| image54 | 1EF3A 3:E43A 16x8 |
| image55 | 1EF4A 3:E44A 16x20 |
| image56 | 1EF72 3:E472 24x20 |
| image57 | 1EFAE 3:E4AE 24x20 |
| image58 | 1EFEA 3:E4EA 24x20 |
| image59 | 1F026 3:E526 16x14 |
| image60 | 1F042 3:E542 16x14 |
| image61 | 1F05E 3:E55E 16x14 |
| image62 | 1F07A 3:E57A 16x14 |
| image63 | 1F096 3:E596 8x8 |
| image64 | 1F09E 3:E59E 8x8 |
| image65 | 1F0A6 3:E5A6 16x8 |
| image66 | 1F0B6 3:E5B6 16x8 |
| image67 | 1F0C6 3:E5C6 24x20 |
| image68 | 1F102 3:E602 24x20 |
| image69 | 1F13E 3:E63E 32x20 |
| image70 | 1F18E 3:E68E 32x20 |
| image71 | 1F1DE 3:E6DE 16x14 |
| image72 | 1F1FA 3:E6FA 16x14 |
| image73 | 1F216 3:E716 16x14 |
| image74 | 1F232 3:E732 24x14 |
| image75 | 1F25C 3:E75C 8x8 |
| image76 | 1F264 3:E764 16x8 |
| image77 | 1F274 3:E774 16x8 |
| image78 | 1F284 3:E784 16x8 |
| image79 | 1F294 3:E794 24x20 |
| image80 | 1F2D0 3:E7D0 24x20 |
| image81 | 1F30C 3:E80C 24x20 |
| image82 | 1F348 3:E848 24x20 |
| image83 | 1F384 3:E884 16x14 |
| image84 | 1F3A0 3:E8A0 16x14 |
| image85 | 1F3BC 3:E8BC 16x14 |
| image86 | 1F3D8 3:E8D8 24x14 |
| image87 | 1F402 3:E902 8x8 |
| image88 | 1F40A 3:E90A 8x8 |
| image89 | 1F412 3:E912 16x8 |
| image90 | 1F422 3:E922 16x8 |
| image91 | 1F432 3:E932 24x24 |
| image92 | 1F47A 3:E97A 24x24 |
| image93 | 1F4C2 3:E9C2 24x24 |
| image94 | 1F50A 3:EA0A 32x24 |
| image95 | 1F56A 3:EA6A 16x16 |
| image96 | 1F58A 3:EA8A 16x16 |
| image97 | 1F5AA 3:EAAA 24x16 |
| image98 | 1F5DA 3:EADA 24x16 |
| image99 | 1F60A 3:EB0A 8x10 |
| image100 | 1F614 3:EB14 16x10 |
| image101 | 1F628 3:EB28 16x10 |
| image102 | 1F63C 3:EB3C 16x10 |
| image103 | 1F650 3:EB50 8x6 |
| image104 | 1F656 3:EB56 16x6 |
| image105 | 1F662 3:EB62 16x6 |
| image106 | 1F66E 3:EB6E 16x6 |
| image107 | 1F67A 3:EB7A 8x4 |
| image108 | 1F67E 3:EB7E 8x4 |
| image109 | 1F682 3:EB82 16x4 |
| image110 | 1F68A 3:EB8A 16x4 |
| image111 | 1F692 3:EB92 8x2 |
| image112 | 1F694 3:EB94 8x2 |
| image113 | 1F696 3:EB96 16x2 |
| image114 | 1F69A 3:EB9A 16x2 |

The title has no stored picture. It is an animation of separate letters, and the last positions make the logo. `image-table` has 4 bytes for each image: half the height, a width code and an address. Width codes 6 and 7 mean 2 bytes and 1 byte. Every letter has several sizes, with four 2-pixel shifts for each size. All are plain, top row first, and are ORed on the screen.

A scene is nine 5-byte records at the addresses in `scenes`, one per object: x and y position, image, script address. Objects 0 to 5 and 6 to 8 are drawn by two passes. Script bytes:

| Byte | Meaning |
|---|---|
| 00 to 7F | Move once, two bits and a sign per axis |
| C8, n | Set the image |
| C9, x, y, n | Move by x, y for n frames |
| CA to CE, three bytes | Curved moves that take speeds from `speed-curve` |
| CF, n | Wait n frames |
| D0, x, y | Set the position |
| D1 | It stops the object |
| D2 | End of the scene |

## End screen

| Item | DSK offset+length^key | Bank:address | Length | Size | Format |
|---|---|---|---|---|---|
| all | 1AC00+900^AA, 1B600+11F0^AB | 7:E000 (5C00) | 1AF0 |  | stage block |
| picture1 | 1B0E1+340^AA | 7:E4E1 (60E1) | 340 | 104x64 | plain bitmap, top-down |
| picture1-attributes | 1B421+68^AA | 7:E821 (6421) | 68 | 13x8 cells | attribute bytes, row by row |
| picture2 | 1B489+77^AA, 1B600+2C9^AB | 7:E889 (6489) | 340 | 104x64 | plain bitmap, top-down |
| picture2-attributes | 1B8C9+68^AB | 7:EBC9 (67C9) | 68 | 13x8 cells | attribute bytes, row by row |
| picture3 | 1B931+340^AB | 7:EC31 (6831) | 340 | 104x64 | plain bitmap, top-down |
| picture3-attributes | 1BC71+68^AB | 7:EF71 (6B71) | 68 | 13x8 cells | attribute bytes, row by row |
| picture4 | 1BCE1+340^AB | 7:EFE1 (6BE1) | 340 | 104x64 | plain bitmap, top-down |
| picture4-attributes | 1C021+68^AB | 7:F321 (6F21) | 68 | 13x8 cells | attribute bytes, row by row |
| handshake1 | 1C081+128^AB | 7:F381 (6F81) | 128 | 64x37 | plain bitmap, top-down |
| handshake2 | 1C1A9+118^AB | 7:F4A9 (70A9) | 118 | 64x35 | plain bitmap, top-down |
| handshake3 | 1C2C1+110^AB | 7:F5C1 (71C1) | 110 | 64x34 | plain bitmap, top-down |
| handshake4 | 1C3D1+100^AB | 7:F6D1 (72D1) | 100 | 64x32 | plain bitmap, top-down |
| handshake-frames | 1AFA5+12^AA | 7:E3A5 (5FA5) | 12 |  | rows, address |
| script | 1ACFE+10C^AA | 7:E0FE (5CFE) | 10C |  | end script |
| text | 1AC6E+90^AA | 7:E06E (5C6E) | 90 |  | chatter blocks |

A picture is 104x64 pixels, plain, top row first, then 13x8 attributes. The script at 5CFE drives the pictures, text, fades and handshake. Its commands 1 to C are: clear and draw a picture, draw a picture, fade in, fade out, handshake with fade, fade the text, wait, restart the handshake, continue the handshake, draw text, clear and draw text, start a radio message. Command D adds 5000 points a thousand times, and writes the final score into the text of the next command.

## Text

| Item | DSK offset+length^key | Bank:address | Length | Size | Format |
|---|---|---|---|---|---|
| attract | 10395+12D^C9 | -:8285 | 12D |  | overlay text |
| results-and-alerts | 0E846+137^5F | -:8C36 | 137 |  | overlay text |
| radio | 0F22D+26A^5F | -:961D | 26A |  | strings |
| radio-blocks | 0F497+9C^5F | -:9887 | 9C |  | chatter blocks |
| panel-words | 0D43F+11^F6 | -:9D2F | 11 |  | strings |

Every string ends at the character with bit 7 set.

- **Overlay text** starts with a delay. Each line is a delay, a style, an attribute, a back buffer address, an attribute address and the string. A 0 after a delay ends the list, and that delay value becomes the next fade state. Style 2 is single height, 3 double height, and 4 and 5 are the same inverted.
- **Chatter blocks** start with the speaker, 0 pilot, 1 Nancy, 2 Raymond, 3 Tony, and then the addresses of the strings. FF ends the block, FE continues at another block, and FC picks one of the three block addresses that follow.
- **Positioned text** in bank 3 has a colour byte, a screen address, low byte first, and the string. Bits 0 to 2 of the colour are the ink. Bit 7 is set for single height; double height is bright in its upper half only. A 0 after a string ends a list.

The target's name and car are only in the text of `target-report` in each stage. There is no separate name table. A message has a priority, and a new one replaces it only when its priority is higher.

## Music, effects and speech

| Item | DSK offset+length^key | Bank:address | Length | Size | Format |
|---|---|---|---|---|---|
| giddy-up | 21500+A8C^2F | 4:C000 | A8C |  | 4 bits per sample, high nibble first |
| lets-go | 21F8C+774^2F, 22800+D72^AA | 4:CA8C | 14E6 |  | 4 bits per sample, high nibble first |
| hold-on | 23572+48E^AA, 23B00+5CC^AB | 4:DF72 | A5A |  | 4 bits per sample, high nibble first |
| times-up | 240CC+ABE^AB | 4:E9CC | ABE |  | 4 bits per sample, high nibble first |
| start-noise | 24B8A+176^AB, 24E00+966^55 | 4:F48A | ADC |  | 4 bits per sample, high nibble first |
| table | 10232+14^C9 | -:8122 | 14 |  | length, address in bank 4 |

| Item | DSK offset+length^key | Bank:address | Length | Size | Format |
|---|---|---|---|---|---|
| note-periods | 1FABC+C0^AB | 3:EFBC | C0 |  | little-endian words |
| arpeggios | 1FB7C+A7^AB | 3:F07C | A7 |  | music data |
| envelopes | 1FC23+8B^AB | 3:F123 | 8B |  | music data |
| tunes | 1FD25+1C^AB | 3:F225 | 1C |  | tune table |
| patterns | 1FD41+3BF^AB, 20200+1AA^55 | 3:F241 | 569 |  | music data |
| drum-1 | 204F2+68^55 | 3:F8F2 | 68 |  | 1 bit per sample, bit 7 first |
| drum-2 | 2055A+E0^55 | 3:F95A | E0 |  | 1 bit per sample, bit 7 first |
| drum-scripts | 20675+124^55 | 3:FA75 | 124 |  | music data |
| ending-drum-2 | 1C5F5+5E^AB | 7:F8F5 (74F5) | 5E |  | 1 bit per sample, bit 7 first |
| ending-drum-1 | 1C653+A0^AB | 7:F953 (7553) | A0 |  | 1 bit per sample, bit 7 first |
| ending-patterns | 1C72B+17^AB | 7:FA2B (762B) | 17 |  | music data |
| ending-data | 1C742+AE^AB | 7:FA42 (7642) | AE |  | music data |

| Item | DSK offset+length^key | Bank:address | Length | Size | Format |
|---|---|---|---|---|---|
| effects | 0E52A+24^5F | -:891A | 24 |  | D, E, routine address |
| crash | 0E56A+5D^5F | -:895A | 5D |  | 1 bit per sample, bit 7 first |
| thud | 0E5DD+20^5F | -:89CD | 20 |  | bytes |

**Speech** plays each nibble as the volume of all three AY channels. One nibble takes 447 T-states without contention, which is 7940 samples a second.

**Title music** is a three-channel AY player at EB9E and EC71 with a drum layer on the beeper. A tune is a tempo and one phrase list per channel. In a phrase list, 0 restarts the list, 1 is followed by a transpose byte, 2 by a repeat count and a phrase, and any other word is a phrase address. In a phrase, 00 to 7F is a note, 80 to 91 are commands, B0 to B7 set the tempo, B8 to CF pick an arpeggio, D0 to DF pick an envelope and E0 to FF set the note length. The commands from 80 are: rest, vibrato off, vibrato on, half-speed vibrato, pitch slide (two bytes), note slide down, note slide up, next phrase, vibrato settings (two bytes), global transpose (one byte), tone, noise, tone and noise, alternate noise, end, tie, click on, click off. `note-periods` has the AY period of each note.

**End music** is beeper drums only. Each data byte has an instrument in bits 0 to 2 and a value in bits 3 to 6.

**In the game**, channels A and B are the siren: the period of A moves between 5A and 8C in steps of 3, and B is 4 less. Channel C is the engine. Its period is 190, or 258 in a tunnel, plus `255 - speed / 2` times 4 in low gear and times 8 in high gear. Turbo replaces it with noise that falls from pitch 3C.

The effects at 891A are beeper sounds: squeal, landing, car crash, scenery crash, obstacle hit, tunnel wall, passing an object, countdown high and countdown low. The lowest priority number wins.

## Shared tables

| Item | DSK offset+length^key | Bank:address | Length | Size | Format |
|---|---|---|---|---|---|
| lane-positions | 10ED5+4^81 | -:A7C5 | 4 |  | bytes |
| speeds-before-sighting | 10ED9+4^81 | -:A7C9 | 4 |  | bytes |
| speeds-after-sighting | 10EDD+4^81 | -:A7CD | 4 |  | bytes |
| car-template | 10D11+14^81 | -:A601 | 14 |  | bytes |
| wobble | 0BFC9+28^DB | -:ACB9 | 28 |  | bytes |
| wobble-by-speed | 0BFF1+A^DB | -:ACE1 | A |  | start index, frames |

| Item | DSK offset+length^key | Bank:address | Length | Size | Format |
|---|---|---|---|---|---|
| start-state | 0D82C+2F^F6 | -:A11C | 2F |  | bytes |

## How the game works

| Item | DSK offset+length^key | Bank:address | Length | Size | Format |
|---|---|---|---|---|---|
| load-a-stage | 10124+23^C9 | -:8014 | 23 |  | code |
| siren | 1016D+34^C9 | -:805D | 34 |  | code |
| write-AY-registers | 101A6+14^C9 | -:8096 | 14 |  | code |
| engine-sound | 101BA+3B^C9 | -:80AA | 3B |  | code |
| play-speech | 10246+5D^C9 | -:8136 | 5D |  | code |
| call-bank-3 | 102BA+5E^C9 | -:81AA | 5E |  | code |
| attract-mode | 1031F+76^C9 | -:820F | 76 |  | code |
| main-loop | 104C5+153^C9 | -:83B5 | 153 |  | code |
| attract-mode-driver | 10618+62^C9 | -:8508 | 62 |  | code |
| briefing-screen | 1067A+16A^C9 | -:856A | 16A |  | code |
| game-over-scene | 1082A+A0^C9 | -:871A | A0 |  | code |
| stage-set-up | 108CA+9A^C9 | -:87BA | 9A |  | code |
| target-caught | 0E645+201^5F | -:8A35 | 201 |  | code |
| fades | 0E97D+9A^5F | -:8D6D | 9A |  | code |
| overlay-text | 0EA30+A5^5F | -:8E20 | A5 |  | code |
| smash-bar | 0EAD5+78^5F | -:8EC5 | 78 |  | code |
| draw-scenery-and-traffic | 0EB4D+F3^5F | -:8F3D | F3 |  | code |
| draw-overhead-objects | 0EC40+11A^5F | -:9030 | 11A |  | code |
| draw-stretchy-objects | 0ED5A+E1^5F | -:914A | E1 |  | code |
| draw-objects-and-clip | 0EE3B+24F^5F | -:922B | 24F |  | code |
| unmasked-plotters | 0F08A+17C^5F | -:947A | 17C |  | code |
| random-numbers | 0F209+13^5F | -:95F9 | 13 |  | code |
| radio-messages | 0F533+1CD^5F, 0D200+95^F6 | -:9923 | 262 |  | code |
| clock-and-continue | 0D2BD+F3^F6 | -:9BAD | F3 |  | code |
| score-and-bonuses | 0D3B0+8F^F6 | -:9CA0 | 8F |  | code |
| panel | 0D450+1E5^F6 | -:9D40 | 1E5 |  | code |
| text | 0D687+133^F6 | -:9F77 | 133 |  | code |
| controls | 0D7C4+63^F6 | -:A0B4 | 63 |  | code |
| scenery-collisions | 0DA87+79^F6, 10B00+167^81 | -:A377 | 1E0 |  | code |
| object-positions | 10C67+95^81 | -:A557 | 95 |  | code |
| target-driver | 10D25+1B0^81 | -:A615 | 1B0 |  | code |
| traffic-spawner | 10EE1+DA^81 | -:A7D1 | DA |  | code |
| traffic-driver | 10FBB+88^81 | -:A8AB | 88 |  | code |
| dust-and-stones | 11043+E3^81 | -:A933 | E3 |  | code |
| helicopter | 11126+162^81 | -:AA16 | 162 |  | code |
| obstacles | 11288+78^81, 0BF00+C9^DB | -:AB78 | 141 |  | code |
| traffic-collisions | 0BFFB+93^DB | -:ACEB | 93 |  | code |
| traffic-projection | 0C08E+12F^DB | -:AD7E | 12F |  | code |
| draw-traffic | 0C1BD+176^DB | -:AEAD | 176 |  | code |
| player-car-driver | 0C351+2B5^DB | -:B041 | 2B5 |  | code |
| player-car-state-and-drawing | 0C606+1B4^DB | -:B2F6 | 1B4 |  | code |
| sighting-and-smash | 0C7BA+7D^DB | -:B4AA | 7D |  | code |
| draw-player-car | 0C837+18D^DB | -:B527 | 18D |  | code |
| masked-plotters | 0C9C4+152^DB | -:B6B4 | 152 |  | code |
| horizon-scroll | 0CB36+8A^DB | -:B826 | 8A |  | code |
| road-state-per-segment | 0CBC0+122^DB | -:B8B0 | 122 |  | code |
| road-edges-and-fork | 0CCE2+175^DB | -:B9D2 | 175 |  | code |
| fork-exit | 0CE57+D5^DB | -:BB47 | D5 |  | code |
| copy-playfield-to-screen | 0CF2C+1BD^DB | -:BC1C | 1BD |  | code |
| map-reader | 0D0E9+17^DB, 01F00+2CF^7B | -:BDD9 | 2E6 |  | code |
| tunnel | 021CF+131^7B, 02300+D5^7C | 0:C0BF | 206 |  | code |
| draw-road | 023D5+5D7^7C | 0:C2C5 | 5D7 |  | code |
| draw-forked-road | 029D1+12F^7C, 05B00+192^FA | 0:C8C1 | 2C1 |  | code |
| curve-projection | 05CBC+16C^FA | 0:CBAC | 16C |  | code |
| height-projection | 05E28+9C^FA | 0:CD18 | 9C |  | code |
| small-multiply | 05EC4+16^FA | 0:CDB4 | 16 |  | code |
| title-screen | 1CE9E+6B2^2F | 3:C59E | 6B2 |  | code |
| music-player | 1F69E+411^AB | 3:EB9E | 411 |  | code |
| music-phrases | 1FCAE+75^AB | 3:F1AE | 75 |  | code |

### Timing

`8422` is the main loop. It has no frame lock: each pass runs all of the logic once and draws once. A pass takes about 350000 T-states without contention, from 270000 to 670000, so the game runs at about 10 passes a second. All the rates below are per pass.

### Road position and projection

The road is a chain of segments. EE00 is a ring of 32 segments with six rows of 32 bytes: curvature, height, lanes, right objects, left objects and hazards. A21E is the ring position, and A21D (`fast_counter`) is the position inside the first segment, 0 to 255.

`BDD9` adds the speed to `fast_counter`. A carry reads one new segment. A speed of 256 or more reads one more each pass. Each new segment moves every hazard one step nearer.

**Heights, `CD18`.** For each of 21 depths, the slopes are summed from near to far, and `y = scale-y x (1 + sum / 64)`. The value counts rows down from the top of a 96-row road area, so 96 is the bottom row of the playfield. The sum starts at minus the first slope times `fast_counter / 256`, which makes the slope change gradually. A second table keeps the running minimum, starting at 96, which the object code uses to hide things behind hills.

**Edges, `CBAC`.** The curvature of the segments moves a pointer through `bend-in`. At each depth, the table value less the player's road position, times `scale-x`, gives the x of the right edge. `left-delta-x` gives the left edge. The code then steps between depths in a straight line, one 16-bit x for each screen row. `B9D2` halves the width twice to get the lane lines. A fork builds two roads, one with `bend-out`.

**Drawing, `C430`.** Rows are drawn from the bottom up. A row is ground, road and ground, filled in 16-pixel units, then edge and lane markings. The ground is a 55/AA pattern that alternates with black by segment. Road is black. Where the road falls behind a crest, rows are skipped until it rises again. The backdrop fills the space above the horizon and scrolls sideways with the curvature, with a range of 20 steps of 4 pixels, and up and down with the slope. `BC1C` copies 240x128 pixels to the screen at row 64 and moves the sky and ground attributes by whole character rows.

### Scenery and sprites

`A557` finds the left and right roadside x for each depth from the lane type. `8F3D` then draws from the farthest slot to the nearest: hazards at that depth, dust, helicopter and tunnel, right object, left object. Objects are clipped at the sides by whole columns, and at the bottom by the hill table.

There is no scaling. A depth picks one of the stored sizes, and stretchy objects repeat rows.

### Player car, `B041` and `B2F6`

Speed runs from 0 to 511 (1FF). The panel shows 82% of it.

| State | Target speed |
|---|---|
| Low gear | 230 |
| High gear | 360 |
| Low gear with turbo | 470 |
| High gear with turbo | 470 up to speed 220, then 695, which the limit of 511 cuts |
| One wheel off the road | 120 |
| Both wheels off the road | 110 |

- **Below target:** add `((target - speed) / 16) | 1`. In high gear under 220 without turbo, add only `(speed / 16) | 1`.
- **Above target:** subtract `((speed - target) / 16) | 1`, with the first part masked to 5 bits.
- **Off the road and too fast:** subtract `(speed / 32) | 1`.
- **No accelerator:** subtract 10. **Brake:** subtract 20. Both replace the value above.
- **Slope:** 1 more or less every third pass.
- **Turbo:** 60 passes. The player has 3 for each stage. The count goes down when the boost ends.
- **Gear:** one button toggles it, with a short lock-out.

Steering builds a force for each side. A held direction adds 4, to a limit of 36 or 3/16 of the speed. Letting go takes off 9. Half the difference goes to the road position (A24A). The centre is 0F5 to 105, a higher value is further left, and the limits are 48 to 1D8. A tunnel narrows them to D1 to 195. In a bend, the curvature moves the car outwards by 3 for each tick of the horizon, plus a correction at the end of the segment. The frame is straight for a half-difference under 6, turning under 12, and hard from 12. A tyre squeal and smoke start when the steering difference is 17 or more and pulls against the drift.

A crest launches the car when the slope changes from up to level or down at enough speed. `jump-parameters` gives the start in `jump-table` and the number of passes, up to 8. The car cannot steer in the air.

### Crashes

`A377` checks one roadside object on each side, at the nearest segment, against the two limits in the object table. A hit starts a spin (`A496`). Each pass takes `(speed / 4) | 3` off the speed until it is under the limit from the object table. The car slides sideways by a value that starts at `max(24, speed / 16 + 16)` and falls by 1/16 each pass. The car is hard over while it spins. A second hit in a spin has no effect.

A tunnel entrance works as an object with a speed limit of 20. Inside the tunnel, the walls make a scrape sound and hold the car on the road.

### Traffic, `A7D1` and `A8AB`

There are six slots of 20 bytes at A166. Slot 0 is the target. The other five hold traffic and obstacles.

| Byte | Contents |
|---|---|
| 0 | FF when used |
| 1, 4 | Distance: segments, fraction |
| 2, 3 | Screen x, 16 bits |
| 5 | Position across the road, 0 to 255 |
| 6 | Height within the segment |
| 7 | Hit state |
| 8 | Collision width |
| 9 | Size table |
| B | Routine called each pass |
| D, E | Approach rate: fraction, segments |
| F | FF target, 80 traffic, 0 to 2 obstacle state |
| 10 | Wobble |
| 11, 12 | Traffic: lane, target lane. Target: 11 is the high byte of the distance |
| 13 | Draw upside down |

A car's own speed is taken from the distance fraction each pass and moves it away. The player's speed brings it nearer.

Traffic starts at distance 21, never with more than three cars out. The delay is the stage's value plus a random 0 to 15, plus 25 after the target is sighted, and counts down by the segments passed. The lane is random within the lanes of the road at that distance. Its speed comes from `speeds-before-sighting` or `speeds-after-sighting` by lane. A car whose lane ends moves over by 5 units a pass. After the sighting, traffic never uses the car that looks like the target.

`AD2F` is the collision test. The car must be closer than 3 segments, or 2 for the target. At any distance but 1, `fast_counter` must also be 80 or more. The left edge of the car, rounded down to 8 pixels, must be under 90, and that edge plus the collision width must be at least 70. The result is a code. It is 4, 3 or 5 for the left part (x under 68), the middle (68 to 77) and the right part of the range. In the second half of the last segment it is 1, 0 or 2 instead, and 0 counts as no hit. A traffic car that is hit disappears, resets the overtaking bonus and starts a player crash with a speed limit of 150. An obstacle that is hit shakes from `wobble` and moves on at twice the player's speed, or 350.

### Target, `A615`

The target starts 868 segments ahead, at 47 across the road, with speed 60. The panel shows this distance.

When it first comes into view, `B4AA` starts the chase: beacon, siren, flashing lights, a message, the smash bar, and the clock set back to 60. From then on, each pass:

- A traffic car within 2 segments in the same lane makes the target change lane, one lane left or right at random.
- Inside 7 segments, when its delay runs out, or when it is in the player's lane, it also changes lane. The delay is the stage's value plus 0 to 31.
- It moves 10 units a pass to the lane position, and stays within the lanes of the road.
- Its speed is 230. For nine passes after each approach delay (stage value plus 0 to 15) it adds 30 for each segment nearer than 13. Inside 6 segments it adds 30 more. All of these are fractions of a segment, in 1/256, for each pass.

The player cannot pass it. At distance 0 it is put back to 1.

A hit gives 10000 points times the stage number, starts a crash with a limit of 200, or 230 with turbo, plus 40, and counts one smash. Collision code 1 counts two smashes, and adds 40000. On a retry the points are a tenth. The target then ignores hits for 4 passes. Twenty smashes stop it. The smash level is 1 from the first hit, then 2 at 4, 3 at 7, 4 at 11, 5 at 14 and 6 at 17. Levels 1 to 3 add smoke and levels 4 to 6 add fire.

### Target caught, `8A35`

| Phase | Action |
|---|---|
| 1 | The game drives. The target moves to position 23, both cars slow down, and both stop 20 passes after the player is within 3 segments |
| 2 | The player's car moves up the screen by 4 a pass to 16, and left by 12 a pass to road position 126 |
| 3 | Wait four passes, then draw the three faces and the arrest text |
| 4 | Add the bonuses, play the success tune and show the score |
| 5 | Fade |
| 6 | Next stage |

### Clock and continue, `9BAD`

The clock starts at 60 and goes down by 1 every 15 passes. At 15 there is a warning. At 0 the player can only steer and coast. When the car has stopped, "time up" speech plays. With a credit left, a 10 second countdown offers to continue. Fire gives 60 seconds, 3 turbos and clears the smashes, and the stage counts as a retry. A game has 2 credits. Without a credit, or at the end of the countdown, the game over scene runs: the target drives into a tunnel behind three barriers.

### Fork, `B9D2` and `BB47`

The branch is chosen when the fork starts to open: the left one if the road position is 10C or more, otherwise the right one. From there the two roads separate by 16 units for every two segments. When they are 256 apart, the untaken road is dropped, the road buffer is filled with a hard bend, and the branch streams start. The wrong branch raises the target's speed from 60 to 95, and gives 40000 points plus 10000 times the stage number.

### Score

| Event | Points |
|---|---|
| Each pass | Take `((2 x speed) mod 256) / 4`, rounded, and read its hexadecimal digits as decimal: 34 at speed 360 |
| Overtaking | 200, then 200 more for each car in a row, up to 8000. A traffic crash resets it |
| Smash | 10000 x stage, a tenth on a retry |
| Stage clear | 100000 x stage, a tenth on a retry |
| Time left | Shown as 5000 for each second. See below for what is added |

The time bonus adds 50000 for each ten seconds correctly. For the single seconds, the original loops on the wrong register at `8B1C`. With 10 seconds or more left and a single-seconds digit that is not 0, it adds 5000 times the millions digits of the score, and adds it 256 times when those are 0. That is 1280000 points. With under 10 seconds left, the count is a leftover register value. The number on the screen is still the time left.

### Tunnel, helicopter and dust

A tunnel draws its entrance at the depth of the entrance segment, then fills the space above and beside the road with a diagonal pattern, and the lights are objects in the side streams. The helicopter comes in from the left at a height of 133, comes down 2 a pass to 97, moves 8 a pass to the middle of the screen, and goes up and down a row a pass, four passes each way. It follows the road position. It is drawn at its own size with what is three segments ahead, and its shadow is on the road there. Command F sends it back to the left. On a dirt track, each new segment gets one stone or dust particle at a random place across the road.

### Random numbers, `95F9`

Three seed bytes: subtract 8D from the first, add 3 to the second, add the two, rotate the sum and the third right, and add them for the result.

## Unknown

- The purpose of the leftover sectors that the loader does not read.
- 7:DAE9 to DAEC and 7:FAF0 to FB00. No pointer in the stage 5 data or the end screen reaches them.
- 1:D132 to D181 (stage 1), 6:EC4E to EC6D (stage 4) and 6:FA3B to FB00 (stage 4). They look like masked bitmap data, but no pointer reaches them.

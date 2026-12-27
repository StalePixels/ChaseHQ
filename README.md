# Chase HQ Enhancer

A mod of the Ocean Spectrum game Chase H.Q. for the ZX Spectrum Next. Its start-up is that of SPO/OGE. It needs a Next with 2 MB of RAM.

The first run downloads the original disk image through the Next's WiFi and saves it as `Chase HQ.dsk`, beside the NEX. Later runs need no network. You can also put the file there yourself. The program checks its size and its CRC32 at each start, and never writes over a file that is on the card.

## Controls

ENTER on the title shows the choice of controls: 1 for the Sinclair keys, 2 for the cursor keys, 3 for a joystick, 4 for the keys of the first column, and 5 for eight keys of your own.

| | Keys | Sinclair | Cursor | Joystick |
|---|---|---|---|---|
| Steer left, right | K, L | 6, 7 | 5, 8 | left, right |
| Accelerate | A | 9 | 7 | up |
| Brake | Z | 8 | 6 | down |
| Change gear | N | 0 | 0 | fire, B on a pad |
| Turbo | SPACE | SPACE | SPACE | SPACE, C, or A on a pad |
| Pause | P | P | P | P, or START on a pad |
| Quit | Q | Q | Q | Q |

The joystick is a Kempston one or a Mega Drive pad, in the left port. Any control ends a pause. The gear key also starts the game and goes on from a screen.

After you have chosen your own keys, 4 plays with them. 1 to 3 keep your keys for turbo, pause and quit.

## Build

You need Docker, with the image `z88dk/z88dk:latest`, git and Python 3.9 or later. After a clone, get the framework:

```
git submodule update --init
```

`make` builds `build/debug/ChaseHQ.nex` and `make release` builds `build/release/ChaseHQ.nex`. `make -j4` is faster. The build does not need the original disk image.

## Licence

The framework in the program, Git Init to Games Hit, is Copyright (c) 2026 Xalior/Stale Pixels, under the [MIT licence](https://github.com/StalePixels/gitinit2gameshit/blob/main/LICENSE).

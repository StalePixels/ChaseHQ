# Chase HQ Enhancer

A mod for the ZX Spectrum Next of Ocean's Spectrum game Chase H.Q. The NEX downloads the original disk image, reads its graphics from it as data, and XORs our own masks over them to make 256-colour pictures. It is in C for z88dk with zsdcc, on the framework at `lib/gitinit2gameshit` (the `sp_` functions) and on SPO/OGE, the start-up and the loads that `spooge.py` made.

**Nothing of the original goes into git, the NEX or a release zip**: no code, no data, no picture made from it. `.gitignore` covers the disk image, what is taken out of it, and the finished PNGs. Masks and palettes are ours and are tracked.

## Where to read

- `src/disk/disk.h`: SPO/OGE's interface for the engine. How to load a group and a palette, and where each picture and table then is.
- `src/chq.h`: the names that the engine uses for it, and the game's own part of the loads.
- `src/spooge.h`: the memory plan of the start-up, and the results.
- `docs/dsk-map.md`: what is on the original disk, and how the original game behaves.
- `gfx/README.md`: the tables, pictures, masks and `tools/masks.py`.
- `src/game/game.h`: the engine: its memory, its state, and the calls between its banks.
- `src/front/front.h`: the title, the briefing, the game-over scene and the ending: what each call needs and leaves.
- `test-game/README.md`: the scenarios of the game. `test-front/README.md`: those of the front.
- The framework's `README.md`, `docs/tools.md`, `docs/getting-started.md`, and the doc of each library folder. Look there before you write a routine.

## The program

The program does not use the zxnDDMA, or any framework folder that needs it. Standard zxnDMA copies are allowed.

### SPO/OGE

These files are as `spooge.py` made them. Do not edit them: the code of the game stays out of them.

| File | What it does |
|---|---|
| `src/boot/` | page `boot`: the start-up screen, the download, the check of the disk image |
| `src/disk/` | page `disk`: the disk image, the loads, the import of the pictures, the loading screen; `far.c` is its part in main memory |
| `src/spooge.h` | the memory plan and the results |
| `spooge.mk` | the build rules |
| `tools/config.py`, `pack.py`, `pictures.py`, `masks.py` | the tools for `game.cfg`, `gfx/pictures.json` and the masks |

`game.cfg` has the title, the colours, the server, the disk image with its size and CRC32, and the place of the loading screen.

`make` writes `src/config.h`, `src/disk/pics.h` and `src/disk/regions.h`. Do not edit them.

### The game's own part

| File | What it does |
|---|---|
| `src/main.c` | start-up: `boot_run`, then `game_run` |
| `src/chq.h` | names for the engine, and the interface of `src/chase` |
| `src/chase/data.c` | main memory: `data_load` and `data_pictures` |
| `src/chase/key.c`, `pieces.h` | bank `ghud`: takes the keys of the disk off a group's data |

A file on the original disk is in pieces in the disk image, because each track starts with a header of its own. Each piece has a key, and each byte is the file's byte XOR the key.

- **Pictures need no keys.** `tools/masks.py` makes the masks from the bytes as they are on the disk, so the mask and those bytes give the picture.
- **The other data needs them off**: tables, texts, music and speech. `load_group` in the engine is a macro in `chq.h` for `data_load`, which calls SPO/OGE's `load_group` and then `data_key`.
- **`data_pictures` is `pictures_again` for data with the keys off.** It puts them on, makes the pictures, and takes them off again. What the game has changed in the data stays.
- `engine_orig_read` is the engine's `orig_read`: SPO/OGE has a function with that name too, and `chq.h` has a macro for the engine's.

### Start-up and the engine

`boot_run` opens the disk image, downloads it first when it is not there, loads the index of the pictures, and shows the original loading screen on Layer 2. Then it returns to `main`, with the loading screen still shown. The engine loads its first groups while the player looks at it.

Interrupts are off, except in the engine. `disk.h` says what an interrupt handler must keep away from during a load.

### The tables

`tools/dskmap/tables.py` writes `gfx/pictures.json` and `src/chase/pieces.h` from `tools/dskmap/dskmap.json`. The pages of the groups are in it. After a change there, run it and then `make`: the numbers in `pics.h` can move. A change to a mask or a palette needs only `make`.

The pages are 48 to 57 for the data, 58 to 64 for the common pictures, 65 to 68 for those of a stage, and 69 to 75 for the title's or the ending's. `chq.h` repeats the ones that the engine names.

| Indexes | In the playfield, the panel and the fonts |
|---|---|
| 0 to 127 | the same in the whole game: `gfx/palettes/common.nxp` |
| 128 to 223 | those of the stage: `gfx/palettes/stage1.nxp` to `stage5.nxp`. Only the pictures of that stage use them |
| 224 to 255 | the engine's. No picture uses them, except 227 |

The loading screen, the title, the briefing and the ending have a palette each, with all 256 indexes. The original has copies of small sprites that are only moved by 4 pixels. They have no picture.

## The engine

`src/game/` is the engine. `game_run` in main memory runs the title, then for each stage the briefing, the load and the play. An arrest leads to the next stage, the last one to `ending_run`, and a game over to `gameover_run`. After both comes the title again. A stage is data. What the code has for each stage is its colours, `looks[]` in `viewset.c`. The road, the scenery, the text, the scores and the sounds come from the loaded original.

| Where | Files | What they do |
|---|---|---|
| main memory | `run.c`, `shared.c`, `sound.c` | the loop, the shared state, the frame interrupt with the sound |
| bank `game` | `rules.c`, `reader.c`, `car.c`, `traffic.c`, `helicopter.c`, `tunnel.c`, `project.c` | the clock, the score and the arrest; the map; the player's car; the target and the traffic; the helicopter; the ends of a tunnel; where the road and the cars are on the picture |
| bank `gview` | `view.c`, `road.c`, `scene.c`, `things.c`, `player.c` | the picture: the road on Layer 2, everything else as sprites |
| bank `gset` | `viewset.c`, `distance.c`, `scenery.c`, `playerset.c`, `sprite.c`, `tiles.c` | what a stage needs before it starts: colours, tables, sprite tiles at every size, the copper's list |
| bank `ghud` | `hud.c`, `roadrows.c`, `tune.c`, `effects.c` | the panel, the radio and the text; the pictures of the road; the player of the original's music; the beeper effects as samples |

### Time

The original works in passes, about ten a second. Here a pass is five steps of a fiftieth. Decisions are made once a pass, by the original's rules, and movement is spread over the steps. At 60 Hz the steps come from a fraction, so the speed of the game is the same. When a picture takes longer than a frame, the game makes up the steps.

### The picture

- **The road** is on Layer 2, in two buffers. Each row is a DMA copy out of a picture of a road row that is made at the start, 512 pixels wide, moved to where the road is. Rows with a closed lane, a fork or a tunnel are more than one copy. The roads of a fork have pictures of their own, half as wide. `kinds[]` says what each segment needs, and `segments` has short ways: for a segment of one row, for one closed side (`pair_draw`) and for two roads (`twin_draw`). The last two work in bytes, so they first look at both ends of the segment, and the general code takes what does not fit.
- **A row is placed by the middle of the road**, or by the edge that shows when a lane is closed, with its size rounded. Placed by one edge, the other one would step.
- **A tunnel** keeps its front and its walls in both buffers from picture to picture. Only the opening is drawn again (`tunnel.c`). Inside, the ground's palette entries have the colour of the wall. `in_tunnel` changes one segment before the end, because what is beyond so near an end costs more as a window than as a whole picture.
- **Everything on the road** is hardware sprites. `gset` draws each thing at each size on the hidden Layer 2 and cuts it into tiles, in RAM. Pattern RAM is a cache of them: a picture uploads only what it does not have.
- **Order.** The nearest thing has the lowest sprite number and is on top. Behind a hill, the rows of a tile that do not show are left out.
- **A sprite that does not show keeps bit 6 of attribute 3** (`HIDDEN`). Without it the sprite has four bytes, and all that follow are wrong.
- **The beam of a bridge** is one tile column. Its sprites are 2, 4 or 8 times as wide (`overhead`).
- **The backdrop** is on Layer 2 when it stands still or the ground cuts it, and sprites over the sky when it moves (`backdrop_place`).
- **A tile can be in more than one slot.** Its `slot` is the last one, and only the loss of that one clears it.
- **The panel** is Layer 2, drawn once. The digits, the text over the playfield and the damage bar are on the tilemap, over the sprites.
- Both the flip and the sprites change after the beam leaves the playfield, in `show_picture`.

Layer 2 palette indexes 0 to 223 are the pictures'. The engine has 224 to 255, and `game.h` lists them.

### The sound

The first AY chip has the engine and the siren, and the second one the arrest tune. Speech, effects and drums are 4-bit samples on one DAC. The copper writes a sample to the DAC on every second video line, and the frame interrupt puts the next frame's samples in its list. So the copper's list also has the sky's colours, and `copper_make` in `viewset.c` builds the whole of it.

### Rules for a change

- Stop the copper before a palette is loaded. Its list selects palette entries, and a running copper puts the load's colours in the wrong ones.
- The controls come from `controls_read` of the front, so the engine and the front's screens use the same ones.
- The program needs a 2 MB Next, and the NEX header says so (`--nex-2mb` in the `Makefile`). `game.h` has the engine's pages. The sprite tiles of a stage (`TILE_PAGES`) and the rows of a fork's roads (`PAGES_FORK`) have pages of their own above 95, so the code of bank `front` and the common data and pictures stay in RAM after the start-up.
- The rules run with the stage's data at `WIN_A` and the end of the common data at `WIN_B`. The macros `ORIG_STAGE` and `ORIG_COMMON` turn an address of the original into a pointer.
- `view_stage` returns 1 when the tiles do not fit in RAM. `stage_load` then tries again with sizes that are further apart.
- Bank `gview` is nearly full. `sp.py size` shows what is free.
- A video frame has 312 lines, and a picture has to fit in it on average.

## The front

`src/front/` is every screen that is not driving. The engine calls `title_run`, `briefing_run`, `gameover_run` and `ending_run` from main memory.

| Where | Files | What they do |
|---|---|---|
| main memory | `front.c`, `fade.c`, `drive.c` | the calls, the frame interrupt of these screens, the controls; the original's fades; the attract drive and the escape of the target, which run on the engine |
| bank `front` | `screen.c`, `chips.c`, `title.c`, `scores.c`, `briefing.c`, `ending.c` | drawing, text and the radio; the copper's list and the drums; the title and the choice of controls; the table of the best scores; the monitoring screen; the end screen |

- **The bank keeps its variables from one call to the next.** Each screen sets its own at its start. `screens_reset`, which `screens_load` calls, sets the ones that no screen sets: `radio_on` and `shot_turn`. A new variable that counts on 0 needs its start value in one of these places.
- **The table of the best scores** is in the title's data, which is loaded once.
- **The drives** (`drive.c`) are in main memory.
- **Scripts and texts come from the loaded data**: the title's scenes, the end script, the tiles of the briefing, the fades, the music and the drums.
- **The panel stays.** It is rows 0 to 63 of Layer 2 and every palette has its colours. A screen hides the playfield with the clip window while it draws (`playfield_show`).
- **The lights of the panel** use palette entries of the engine that these screens' palettes need. `screen_begin` and `screen_end` change their pixels to the pictures' own entries and back.
- **Letters of the title and the handshake** are sprites. The fades are one tile over the playfield.
- **Pictures of the ending fade one by one**: a picture is drawn again in the nearest darker colours of the palette.
- **The sound** goes through `sound.c`. `caught` is set to `CAUGHT_ARREST`, which keeps the engine and the siren silent.
- The tile numbers, the tilemap colours and the place of the lights are in `src/game/panel.h`, for `hud.c` and for the front.

The original has a hidden test mode, for a set of keys in its menu. This program does not have it.

## How this project is built

- `Makefile` is the hand-written build. It includes `spooge.mk` and `banks.mk`.
- `banks.mk` belongs to `sp.py`. Do not edit it; run `sp.py` to change it.
- `src/main.lst` lists the files compiled into main memory. Each bank has
  `src/<bank>/<bank>.lst`. Paths in a `.lst` are relative to the `.lst`.
  A line `@path.lst` takes in another list; `sp.py lib add` writes one for a
  library function with a list of its own (the framework's docs/tools.md).
- `make` builds `build/debug/ChaseHQ.nex`. `make release` builds `build/release/ChaseHQ.nex`,
  with zsdcc's slower, deeper register allocator search. Each type builds only what changed in its own
  folder: change type without `make clean`. `test-front/README.md` has the
  build for its tests.
- `-startup=31` leaves z88dk's console out. Do not use `printf` or the other `stdio` functions.
- A build needs neither the disk image nor the PNGs. `tools/masks.py` needs the disk image at `original/Chase HQ.dsk`, and the tests need the file that `CHQ_DSK` names.

## Use sp.py, not hand edits

`sp.py` is `lib/gitinit2gameshit/tools/sp.py`. Run it from this directory.

- `sp.py bank add NAME NUMBER` makes a 16K bank and adds it to `banks.mk`.
  `sp.py bank add NAME PAGE --page` makes an 8K page instead.
- `sp.py bank list` shows main memory and the banks, with their files.
- `sp.py lib add FUNCTION BANK` adds a library function, and every library
  function it calls, to a list. `BANK` is a bank name, a bank number, a page
  name, or `main`. Read its warnings: they quote the doc rules about where the
  function may be linked.
- `sp.py core set VERSION` states the core version the project requires, for
  example 3.03.03. A framework folder that needs a newer core stops the build.
- `sp.py check` compiles every framework file.
- `sp.py size` lists the bytes that each bank and page uses and has free, after
  a build. With a bank or page name, or `main`, it lists what is in it.
- `sp.py trk compile SONG.spm --out FILE` compiles a song for the music player,
  the framework's `tracker` folder (`docs/tracker.md`).

Your own `.c` files go in the `.lst` of the bank, or of main memory, where they
belong. Code in a bank runs at 0xC000; call it from main memory with `sp_far16`
or `sp_far16_ptr`. Code in a page runs at 0xC000 too; call it with `sp_far8` or
`sp_far8_ptr` (see the framework's `docs/mem.md`).

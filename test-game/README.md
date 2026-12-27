# Scenarios of the game

`run.sh` plays the game in the emulator and checks it by its memory. `test-front/` has the tests of the front.

Set these variables. `run.sh` stops and names the one that is missing.

| Variable | What it is |
|---|---|
| `CHQ_DSK` | the original disk image |
| `CHQ_RUNS` | a folder for the results |
| `PINESY_HARNESS` | the folder of pinesy-harness |
| `PINESY_HARNESS_IMAGES` | a folder for the clones of the SD card. A run deletes its clone when it ends |

```
make
test-game/run.sh             all of them but `whole`
test-game/run.sh worst left  some
```

Every scenario starts at the title and goes through the briefing.

| Name | What happens | What it checks |
|---|---|---|
| `worst` | The same busy scene without end: a bend over a hill, trees on both sides, the target with smoke, three cars | The picture rate |
| `left`, `right` | Stage 1 from its start, with that branch at the fork, through the tunnel | The picture rate, the way through, that no sprite is left out |
| `catch` | The target is near and needs one more hit | Each step of the arrest, the bonus, and stage 2 after it |
| `over` | The clock runs out and there is no credit | Time up, game over, then the scores, the title and a new game |
| `stage2` to `stage5` | That stage from its start, through its fork | The picture rate, the way through, the helicopter in stages 2 and 4 |
| `keys`, `kempston`, `md` | One control after the other, on the keyboard, a joystick and a Mega Drive pad | That the game sees that one and no other |
| `menu-own`, `menu-keys`, `menu-sinclair`, `menu-cursor`, `menu-kempston`, `menu-md` | The controls are chosen in the title's menu by key presses, then each one is tried in the game | All eight controls, that a pause stands still and ends, that quit ends the game |
| `pause` | Pause and on again | That the game stands still and goes on |
| `hz60` | Stage 1 at 60 Hz | The picture rate, and the speed of the game |
| `whole` | All five stages, each to its arrest by the driver, then the ending and the title. The clock is held, and all else is the driver's. It takes minutes | The five arrests and the new game |

Every scenario also checks the colours of Layer 2 against `gfx/palettes/`, and that each sprite shows its own tile.

A run's files go to `game-debug/NAME` or `game-release/NAME` in `CHQ_RUNS`. `BUILD_DIR` and `BUILD_TYPE` choose the build.

`auto.lua` is the driver. It reads the engine's variables by their names in the link map, holds the keys, and writes a line for each picture to `auto.txt`. Its first lines have its options. `menu.lua` presses the keys of the menu and writes nothing to memory. `worst.lua` writes the variables of the busy scene each frame.

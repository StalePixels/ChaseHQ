# Scenarios of the front

`run.sh` runs the title, the briefing, the game-over scene and the ending in the emulator, and checks them by the program's memory.

Set these variables. `run.sh` stops and names the one that is missing.

| Variable | What it is |
|---|---|
| `CHQ_DSK` | the original disk image |
| `CHQ_RUNS` | a folder for the build and the results. The Makefile here needs it too |
| `PINESY_HARNESS` | the folder of pinesy-harness |
| `PINESY_HARNESS_IMAGES` | a folder for the clones of the SD card. A run deletes its clone when it ends |

```
make -f test-front/Makefile
test-front/run.sh                    all of them
test-front/run.sh scores ending      some
```

| Name | What happens | What it checks |
|---|---|---|
| `scene1` to `scene5` | One scene of the title | That it takes the time of the original's script |
| `controls` | The menu, eight new keys, then a start with the new gear key | The keys, and that the title returns |
| `attract` | No key at all | The music, the last drums, the drive, and the title again |
| `briefing` | Stage 2, to its end | The states of the radio, and that the screen returns |
| `scores` | The target gets away, then three initials | The new row in the table |
| `ending` | One press, then the score runs up | The final score |

The Makefile here builds the program with `front.c` in place of `src/main.c`. It does the start-up, and then runs the screen that the script asks for. `front.lua` holds the keys and writes `front.txt`, a line for each frame. It can also save the screen, every frame of a time, or all RAM; its first lines say how. The build goes to `build-front`, and a run's files to `front/NAME`, in `CHQ_RUNS`.

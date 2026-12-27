#!/bin/bash
# Runs the scenarios of the game itself: test-game/run.sh [NAME...], all of them
# with no name but `whole`, which takes minutes. CHQ_DSK is the original's disk image. BUILD_DIR is build unless
# it is set, and BUILD_TYPE is debug. The runs go to CHQ_RUNS. The README has
# what each one checks.
cd "$(dirname "$0")/.." || exit 1
: "${CHQ_DSK:?set CHQ_DSK to the disk image of the original}"
: "${CHQ_RUNS:?set CHQ_RUNS to a folder for the results}"
: "${PINESY_HARNESS:?set PINESY_HARNESS to the folder of pinesy-harness}"
: "${PINESY_HARNESS_IMAGES:?set PINESY_HARNESS_IMAGES to a folder for the clones of the SD card}"
DIR=${BUILD_DIR:-build}
TYPE=${BUILD_TYPE:-debug}
OUT=$PWD/$DIR/$TYPE
mkdir -p "$CHQ_RUNS"
RUNS=$(cd "$CHQ_RUNS" && pwd)/game-$TYPE
export CHQ_DSK CHQ_NEX=$OUT/ChaseHQ.nex CHQ_MAP=$OUT/tmp/ChaseHQ.map
IMAGES=$PINESY_HARNESS_IMAGES/game-$TYPE
HARNESS=$PINESY_HARNESS/run.py
export CHQ_PALETTES=$PWD/gfx/palettes
near='if not near and P.frames > 100 then near = true poke("cars", 2, 30) poke("cars", 3, 0) end
if P.stage == 1 and P.sighted == 1 and P.caught == 0 then
  if P.target_dist > 8 then poke("cars", 2, 4) end
  if P.smashes < 19 then poke("smashes", 0, 19) end
  if P.target_x > 95 and P.target_x < 125 and P.speed > 200 then poke("cars", 2, 1) end
end'
# the end of the first try counts as the arrest of the stage before the one to see
other='if not near and P.frames > 60 then near = true poke("stage", 0, STAGE - 1) poke("stage_end", 0, 1) end'
# all else is the driver's: its time never runs out
held='if P.caught == 0 and P.clock_left < 0x20 then poke("clock_left", 0, 0x40) end'

one() {
    local scn=stage seconds=62 probe=auto
    unset CHQ_AUTO CHQ_BRANCH CHQ_POKES CHQ_INPUT CHQ_HZ CHQ_PAUSE CHQ_UNTIL
    case $1 in
    worst) probe=worst seconds=48; export CHQ_AUTO=none CHQ_WORST_AT=26;;
    left | right) seconds=108; export CHQ_BRANCH=$1;;
    catch) seconds=95; export CHQ_AUTO=hit CHQ_POKES=$near;;
    over) seconds=80; export CHQ_AUTO=idle CHQ_POKES='if not near and P.frames > 100 then near = true poke("clock_left", 0, 2) poke("credits", 0, 0) poke("score", 2, 0x34) end';;
    stage[2-5]) seconds=115; export CHQ_AUTO=hit CHQ_POKES=${other/STAGE/${1#stage}};;
    keys | kempston | md) seconds=31; export CHQ_AUTO=input CHQ_INPUT=$1;;
    menu-*) probe=menu seconds=90; export CHQ_MENU=${1#menu-};;
    pause) seconds=45; export CHQ_PAUSE="32 36";;
    hz60) export CHQ_HZ=60;;
    whole) seconds=1900; export CHQ_AUTO=hit CHQ_POKES=$held
        # the briefing sets caught too, so only after the car has driven
        export CHQ_UNTIL='(function() if P.stage == 5 and P.stage_end == 0 and P.caught == 0 and P.speed > 200 then last = true end if last and P.caught == 4 then five = five or t end return five and t > five + 90 end)()';;
    *) echo "no scenario $1"; return 1;;
    esac
    # a folder of images for each: runs of one scenario must not share it
    export PINESY_HARNESS_IMAGES=$IMAGES/$1
    export PINESY_HARNESS_RUNS=$RUNS/$1 PINESY_HARNESS_PROBE=$PWD/test-game/$probe.lua
    mkdir -p "$PINESY_HARNESS_RUNS"
    # the clone of the SD card goes when the run ends, however it ends
    trap 'rm -f "$(readlink "$PINESY_HARNESS_RUNS/stage/latest/sd.img")"' EXIT
    # four more: the start-up checks the CRC32 of the disk image
    sed "s/^seconds .*/seconds $((seconds + 4))/" test-game/scenarios/$scn.scn > "$PINESY_HARNESS_RUNS/$scn.scn"
    "$HARNESS" "$PINESY_HARNESS_RUNS/$scn.scn" > "$PINESY_HARNESS_RUNS.log" 2>&1
    local wrote=auto
    [ $probe = menu ] && wrote=menu
    python3 test-game/check.py "$1" "$PINESY_HARNESS_RUNS/$scn/latest/$wrote.txt"
}

mkdir -p "$RUNS"
[ $# = 0 ] && set -- worst left right catch over stage2 stage3 stage4 stage5 keys kempston md pause hz60 \
    menu-own menu-keys menu-sinclair menu-cursor menu-kempston menu-md
fail=0 n=0 pids=()
for name; do
    one "$name" &
    pids+=($!)
    n=$((n + 1))
    # seven at a time
    if [ $((n % 7)) = 0 ]; then
        for p in "${pids[@]}"; do wait "$p" || fail=1; done
        pids=()
    fi
done
for p in "${pids[@]}"; do wait "$p" || fail=1; done
exit $fail

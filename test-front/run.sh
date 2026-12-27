#!/bin/bash
# Runs the front screens in the emulator and checks them by the program's memory:
# test-front/run.sh [NAME...], all of them with no name. CHQ_DSK is the
# original's disk image. The README has what each one checks.
cd "$(dirname "$0")/.." || exit 1
: "${CHQ_DSK:?set CHQ_DSK to the disk image of the original}"
: "${CHQ_RUNS:?set CHQ_RUNS to a folder for the results}"
: "${PINESY_HARNESS:?set PINESY_HARNESS to the folder of pinesy-harness}"
: "${PINESY_HARNESS_IMAGES:?set PINESY_HARNESS_IMAGES to a folder for the clones of the SD card}"
mkdir -p "$CHQ_RUNS"
CHQ_RUNS=$(cd "$CHQ_RUNS" && pwd)
OUT=$CHQ_RUNS/build-front/${BUILD_TYPE:-debug}
export CHQ_DSK CHQ_NEX=$OUT/ChaseHQ.nex CHQ_MAP=$OUT/tmp/ChaseHQ.map
IMAGES=$PINESY_HARNESS_IMAGES/front
HARNESS=$PINESY_HARNESS/run.py
export PINESY_HARNESS_PROBE=$PWD/test-front/front.lua
RUNS=$CHQ_RUNS/front
# the original's own keys: gear N, gas A, brake Z, left K, right L
keys='controls=25:22:20:08:26:1F:11:19 controls_chosen=1'

one() {
    local seconds
    export FRONT_ARG=1 FRONT_POKES="$keys" FRONT_KEYS= FRONT_DUMPS= FRONT_WATCH='front_music front_steps front_sound'
    case $1 in
    scene1) seconds=17 FRONT_RUN=1 FRONT_POKES='scene_bits=10';;
    scene2) seconds=17 FRONT_RUN=1 FRONT_POKES='scene_bits=01';;
    scene3) seconds=17 FRONT_RUN=1 FRONT_POKES='scene_bits=02';;
    scene4) seconds=17 FRONT_RUN=1 FRONT_POKES='scene_bits=04';;
    scene5) seconds=17 FRONT_RUN=1 FRONT_POKES='scene_bits=08';;
    controls) seconds=36 FRONT_RUN=1 FRONT_POKES=
        FRONT_KEYS='4:ENTER:0.2 5:5:0.2 6:A:0.2 7:B:0.2 8:C:0.2 9:D:0.2 10:ENTER:0.2 11:SPACE:0.2 12:Q:0.2 13:1:0.2 14.5:4:0.2 20:A:0.2'
        FRONT_WATCH="controls controls+1 controls+2 controls+3 controls+4 controls+5 controls+6 controls+7";;
    attract) seconds=120 FRONT_RUN=1 FRONT_WATCH="$FRONT_WATCH speed/2";;
    briefing) seconds=50 FRONT_RUN=2 FRONT_ARG=2 FRONT_WATCH=radio_on;;
    scores) seconds=42 FRONT_RUN=3 FRONT_POKES="score=0:50:34:9 $keys" FRONT_DUMPS=29
        FRONT_KEYS='17:L:0.6 18.5:N:0.2 19:K:0.3 20:N:0.2 21:L:0.2 22:N:0.2' FRONT_WATCH='cars cars+2/2 speed/2';;
    ending) seconds=30 FRONT_RUN=4 FRONT_POKES="score=0:50:34:5 $keys" FRONT_KEYS='3:N:0.2 14:N:0.2'
        FRONT_WATCH='score score+1 score+2 score+3';;
    *) echo "no test $1"; return 1;;
    esac
    export FRONT_RUN FRONT_POKES FRONT_KEYS FRONT_WATCH FRONT_ARG FRONT_DUMPS
    # a folder of images for each: runs at the same time must not share it
    export PINESY_HARNESS_IMAGES=$IMAGES/$1 PINESY_HARNESS_RUNS=$RUNS/$1
    mkdir -p "$RUNS/$1" "$PINESY_HARNESS_IMAGES"
    # the clone of the SD card goes when the run ends, however it ends
    trap 'rm -f "$(readlink "$PINESY_HARNESS_RUNS/front/latest/sd.img")"' EXIT
    # four more: the start-up checks the CRC32 of the disk image
    sed "s/^seconds .*/seconds $((seconds + 4))/" test-front/scenarios/front.scn > "$RUNS/$1/front.scn"
    "$HARNESS" "$RUNS/$1/front.scn" > "$RUNS/$1.log" 2>&1
    python3 test-front/check.py "$1" "$RUNS/$1/front/latest"
}

[ $# = 0 ] && set -- scene1 scene2 scene3 scene4 scene5 controls attract briefing scores ending
fail=0 n=0 pids=()
for name; do
    one "$name" &
    pids+=($!)
    n=$((n + 1))
    # five at a time
    if [ $((n % 5)) = 0 ]; then
        for p in "${pids[@]}"; do wait "$p" || fail=1; done
        pids=()
    fi
done
for p in "${pids[@]}"; do wait "$p" || fail=1; done
exit $fail

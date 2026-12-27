/* The map: six streams of bytes that make the road ahead, a segment at a
 * time. docs/dsk-map.md has their format. */
#include <stdint.h>
#include <string.h>
#include <arch/zxn.h>

#include "game/game.h"
#include "game/rules.h"

/* The streams, in the order of the original's setup block. */
#define S_CURVE       0
#define S_SLOPE       1
#define S_LANES       2
#define S_RIGHT       3
#define S_LEFT        4
#define S_HAZARDS     5
#define STREAMS       6

#define COMMON(dat)   (COMMON_BASE + (dat))

/* Where each stream goes on while the road forks. */
static const uint16_t fork_stream[STREAMS] = {
    COMMON(DAT_ROAD_FORK_CURVATURE), COMMON(DAT_ROAD_FORK_HEIGHT), COMMON(DAT_ROAD_FORK_LANES),
    COMMON(DAT_ROAD_FORK_OBJECTS) + 1, COMMON(DAT_ROAD_FORK_OBJECTS), COMMON(DAT_ROAD_FORK_HAZARDS)
};
/* And after it, in the left branch and in the right one. */
#define EXIT(n)       (COMMON(DAT_ROAD_FORK_EXIT) + (n))
static const uint16_t exit_stream[2][STREAMS] = {
    { EXIT(10), EXIT(15), EXIT(20), EXIT(2), EXIT(6), EXIT(0) - 1 },
    { EXIT(10), EXIT(15), EXIT(32), EXIT(6), EXIT(2), EXIT(0) - 1 }
};

static uint16_t at[STREAMS];                /* the byte read last */
static uint16_t branch[2][STREAMS];         /* the two ways at a fork */
static uint16_t taken[STREAMS];
static uint8_t count[STREAMS];              /* segments left of that byte */
static uint8_t value[STREAMS];
static uint8_t lanes_next;                  /* the lane byte after a change */
static uint8_t skip_objects;
static int8_t slope_before;

int8_t incline;
uint8_t passed_side;

static const uint8_t *orig(uint16_t a)
{
    return a < COMMON_BASE ? ORIG_STAGE(a) : ORIG_COMMON(a);
}

/* A command that only the hazard stream has. */
static void command(uint8_t c)
{
    if (c < 10) {
        value[S_HAZARDS] = c - 3;
    } else if (c < 13) {
        arrow = c - 10;
        if (arrow)
            arrow_branch = arrow;
    } else if (c < 15) {
        no_traffic = c - 13;
    } else {
        helicopter_command(c);
    }
}

/* Moves a stream to its next byte that is not a command, and returns it. */
static uint8_t next(uint8_t s)
{
    uint16_t a = at[s] + 1;
    const uint8_t *p;

    for (;;) {
        p = orig(a);
        if (*p)
            break;
        switch (p[1]) {
        case 0:
            a = *(const uint16_t *)(p + 2);
            break;
        case 1:
            a = taken[s];
            break;
        case 2:
            branch[0][s] = *(const uint16_t *)(p + 2);
            branch[1][s] = *(const uint16_t *)(p + 4);
            a = fork_stream[s];
            break;
        default:
            command(p[1]);
            a += 2;
            break;
        }
    }
    at[s] = a;
    return *p;
}

/* A stream with the length in the high nibble and the value in the low one. */
static uint8_t nibble(uint8_t s)
{
    uint8_t b;

    if (!count[s]) {
        b = next(s);
        count[s] = b >> 4;
        value[s] = b & 15;
    }
    --count[s];
    return value[s];
}

static uint8_t lanes(void)
{
    uint8_t b;

    if (!count[S_LANES]) {
        count[S_LANES] = next(S_LANES) - 1;
        ++at[S_LANES];
        b = *orig(at[S_LANES]);
        lanes_next = b & (uint8_t)~LANE_HALF1;
        return b & (uint8_t)~LANE_HALF2;
    }
    --count[S_LANES];
    b = lanes_next;
    lanes_next &= (uint8_t)~(LANE_HALF1 | LANE_HALF2);
    return b;
}

void segment(void)
{
    uint8_t slot = ring_at, v;
    int8_t s, before;

    ring_at = (ring_at + 1) & RING_MASK;
    ++segments_read;
    if (ring_right[slot])
        passed_side |= 1;
    if (ring_left[slot])
        passed_side |= 2;

    v = nibble(S_CURVE);
    s = (int8_t)((v & 7) << 1);
    ring_curve[slot] = v & 8 ? -s : s;
    ring_slope[slot] = (int8_t)(nibble(S_SLOPE) - 8);
    ring_lanes[slot] = lanes();
    if ((ring_lanes[slot] & LANE_FORK) == 0x41)
        tunnel_near = RING + 1;
    else if (tunnel_near && !--tunnel_near)
        in_tunnel = tunnel_end = 0;
    ring_right[slot] = ring_left[slot] = ring_hazard[slot] = 0;
    specks[slot].model = 0;
    if (skip_objects) {
        skip_objects = 0;
    } else {
        skip_objects = 1;
        ring_right[slot] = nibble(S_RIGHT);
        ring_left[slot] = nibble(S_LEFT);
        if (!count[S_HAZARDS])
            count[S_HAZARDS] = next(S_HAZARDS);
        --count[S_HAZARDS];
        ring_hazard[slot] = value[S_HAZARDS];
    }

    /* what the new first segment does to the car and to the horizon */
    s = ring_slope[(ring_at + 2) & RING_MASK];
    incline = s < 0 ? -(int8_t)((uint8_t)-s >> 1) : s >> 1;
    s = ring_slope[ring_at];
    pitch = 0;
    if (s >= 3)
        pitch = 6;
    else if (s <= -3)
        pitch = 3;
    before = slope_before;
    slope_before = s;
    crest(before, s);

    traffic_segment();

    if (fork_started) {
        /* every second segment the two roads are 16 pixels further apart */
        if (fork_half) {
            fork_half = 0;
            fork_gap += 16;
        } else {
            fork_half = 1;
        }
    }
}

void reader_begin(void)
{
    const uint16_t *setup = (const uint16_t *)ORIG_STAGE(0x5D1D);
    uint8_t i;

    ring_at = 0;
    memset(ring_curve, 0, RING);
    memset(ring_slope, 0, RING);
    memset(ring_lanes, 0, RING);
    memset(ring_right, 0, RING);
    memset(ring_left, 0, RING);
    memset(ring_hazard, 0, RING);
    memset(specks, 0, sizeof(specks));
    specks_out = 0;
    memset(count, 0, sizeof(count));
    memset(value, 0, sizeof(value));
    fork_seen = fork_started = fork_right = fork_half = 0;
    tunnel_near = in_tunnel = tunnel_end = 0;
    fork_gap = 0;
    arrow = arrow_branch = no_traffic = helicopter = 0;
    road_frac = 0;
    skip_objects = 0;
    slope_before = 0;
    road_pos = (int16_t)(*setup << 5);
    for (i = 0; i < STREAMS; ++i)
        at[i] = *++setup;
    for (i = 0; i < RING; ++i)
        segment();
    segments_read = 0;
    passed_side = 0;
}

/* Which way the car goes at a fork, and the end of the fork. */
void fork_check(void)
{
    uint8_t i, way, turn, lane;

    if (!fork_seen)
        return;
    if (!fork_started) {
        if (fork_depth || ring_lanes[ring_at] & LANE_HALF1)
            return;
        fork_started = 1;
        fork_right = road_pos < (0x10C << 5);
        if (arrow_branch == fork_right + 1) {
            say(TEXT_LETS_GO, 20);
        } else {
            rate_set(&cars[0], 95);
            bonus_add(stage + 4, 0);
            say(TEXT_WRONG_WAY, 20);
        }
        return;
    }
    if (fork_gap < 256)
        return;

    /* only the road that the car is on is left */
    way = fork_right;
    for (i = 0; i < STREAMS; ++i) {
        at[i] = exit_stream[way][i];
        taken[i] = branch[way][i];
        count[i] = 0;
    }
    turn = way ? 4 : (uint8_t)-4;
    lane = way ? 3 : 1;
    for (i = 0; i < RING; ++i) {
        ring_curve[i] = (int8_t)turn;
        ring_lanes[i] = lane;
        if (way)
            ring_right[i] = 0;
        else
            ring_left[i] = 0;
    }
    fork_started = fork_seen = fork_right = fork_half = 0;
    fork_gap = 0;
    skip_objects = 0;
}

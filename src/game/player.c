/* The player's car with its smoke, beacon and crash, and what flies off or
 * burns on the target. What is in front comes first. */
#include <stdint.h>
#include <arch/zxn.h>

#include "game/game.h"
#include "game/view.h"

#define CAR_X         96
#define CAR_ROW       118           /* the row under the car */
#define SHADOW_ROW    121
#define SMOKE_ROW     120

/* Larger than any size: a thing has its largest one then, and the things of the
 * player's car have only one. */
#define ONE           0

static void single(uint8_t thing, int16_t x, int16_t y, uint8_t flip)
{
    thing_x = x;
    thing_y = y;
    thing_flip = flip;
    thing_put(thing, ONE);
}

/* One picture of the beacon, the crash or the stop sign. */
static void overlay_put(uint8_t n, uint8_t flip)
{
    const uint8_t *f = TA->overlay[n];
    int16_t y = (uint8_t)(f[0] + 121) + 1 - jump_rows - car_up;

    if (pitch)
        y += pitch == 3 ? -1 : 1;
    single(THING_OVERLAY + (f[2] >> 2), (uint8_t)(f[1] + 128), y, flip);
}

void player_place(void)
{
    uint8_t i, at, bob = passes >> 1, flip = lean_left ? FLIP_SIDEWAYS : 0;
    const uint8_t *way;

    thing_clip = 128;
    /* a turbo each, and the last one turns while it burns */
    for (i = 0; i < turbos; ++i)
        single(THING_TURBO + (turbo_time && i == turbos - 1 ? passes % 3 : 0), 8 + (i << 4), 127, 0);
    if (caught == CAUGHT_ARREST) {
        single(THING_FACE, 40, 80, 0);
        single(THING_FACE + 1, 160, 80, 0);
        single(THING_FACE + 2, 200, 80, 0);
    }
    if (!jump_time && (skid | turbo_time | smoke | (uint8_t)(off_road == 2))) {
        i = THING_EXHAUST + ((skid ? passes : bob) & 3);
        single(i, 143, SMOKE_ROW - car_up, 0);
        single(i, 87, SMOKE_ROW - car_up, FLIP_SIDEWAYS);
    }
    if (beacon == 2) {
        i = bob & 1;
        if (lean)
            i += lean_left ? 4 : 2;
        overlay_put(i, 0);
    }

    i = lean + pitch + bounce;
    if (i >= 9)
        i -= 9;
    single(THING_CAR + i, CAR_X, CAR_ROW - jump_rows - car_up, flip);
    single(THING_SHADOW + lean, CAR_X, SHADOW_ROW - car_up, flip);

    if (hand == 2) {
        i = 36;
        if (lean == 2)
            i = 37 + lean_left;
        overlay_put(i, 0);
    } else if (beacon == 1) {
        i = 6 + beacon_frame;
        if (lean == 2)
            i += lean_left ? 14 : 7;
        if (beacon_frame < 4)
            overlay_put(i + 1, 0);
        overlay_put(i, 0);
    }
    if (crash_burst) {
        i = 24 + crash_side * 3;
        if (lean == 2)
            i += 1 + lean_left;
        overlay_put(i, passes & 1 ? FLIP_SIDEWAYS : 0);
    }
    if (debris) {
        at = debris > 9 ? 17 : (uint8_t)(debris << 1) - 1;
        for (i = 0; i < 3; ++i) {
            way = TA->debris_way[TA->debris_path[debris_kind][i]];
            single(THING_DEBRIS + ((way[0] + passes) & 3), way[at + 1], way[at] + 1, 0);
        }
    }
    if (arrow)
        single(THING_ARROW, 116, 49, arrow == 2 ? FLIP_SIDEWAYS : 0);
}

/* What the damage does to the target, s rows from the horizon. */
void target_place(uint16_t s)
{
    uint16_t scale = SCALE(s);
    int16_t x = cars[0].x, y = cars[0].y;
    uint8_t i, n, age, up, size = SIZE_AT(s);

    if (scale > 256)
        scale = 256;
    thing_flip = 0;
    n = smash_level > 3 ? 3 : smash_level;
    for (i = 0; i < n; ++i) {
        age = (uint8_t)(passes + (i << 1)) % 6;
        up = i == 0 ? 0 : i == 1 ? 12 : 8;
        thing_x = x + mulhi((int16_t)(i << 4) << 8, scale);
        thing_y = y - mulhi((int16_t)up << 8, scale) - age;
        thing_put(THING_PUFF + 5 - age, size);
    }
    if (smash_level >= 4) {
        thing_x = x + mulhi(8 << 8, scale);
        thing_y = y - mulhi(18 << 8, scale);
        thing_put(THING_FIRE + (uint8_t)((smash_level - 4) << 1) + ((passes >> 1) & 1), size);
    }
    if (smash_level < 5 && scale > 110 && !caught) {
        i = thing_clip;
        thing_clip = 128;
        single(THING_HERE, x + mulhi(48 << 8, scale), y - mulhi(36 << 8, scale), 0);
        thing_clip = i;
    }
}

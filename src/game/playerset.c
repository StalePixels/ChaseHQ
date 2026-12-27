/* The things of the player's car and of the damage to the target. */
#include <stdint.h>

#include "game/game.h"
#include "game/view.h"

#define CAR_FRAMES    9
#define CAR_PARTS     5             /* body, top, bottom, left, right */

/* Where the parts of the car are in its 56 columns. */
static const uint8_t part_x[CAR_PARTS] = { 8, 8, 8, 0, 48 };

/* A thing with one size, its own. */
static void single(uint8_t t, const picture_t *im)
{
    thing_make(t, im, 1, size_one, 1);
}

void player_make(void)
{
    uint8_t i, j, high, rec[6], up[CAR_PARTS];
    uint16_t at, fire;
    picture_t im[CAR_PARTS];

    at = COMMON_BASE + DAT_PLAYER_CAR1;
    for (i = 0; i < CAR_FRAMES; ++i) {
        for (j = 0; j < CAR_PARTS; ++j, at += 4) {
            orig_read(at, rec, 4);
            up[j] = rec[0];
            picture_find(*(uint16_t *)(rec + 2), &im[j]);
            thing_colours(&im[j]);
        }
        thing_begin(THING_CAR + i, size_one, 1);
        spr_flip = 0;
        high = 0;
        for (j = 0; j < CAR_PARTS; ++j) {
            spr_x = part_x[j];
            spr_bottom = 128 - up[j];
            spr_w = im[j].w;
            spr_h = im[j].h;
            if (up[j] + im[j].h > high)
                high = up[j] + im[j].h;
            sprite(&im[j]);
        }
        image_cut(56, high);
    }
    /* after the frames: three shadows, then four puffs of smoke */
    for (i = 0; i < 3; ++i, at += 4) {
        orig_read(at, rec, 4);
        picture_find(*(uint16_t *)(rec + 2), im);
        single(THING_SHADOW + i, im);
    }
    for (i = 0; i < 4; ++i, at += 6) {
        orig_read(at, rec, 6);
        picture_find(*(uint16_t *)(rec + 4), im);
        single(THING_EXHAUST + i, im);
    }
    orig_read(COMMON_BASE + DAT_PLAYER_OVERLAY_FRAMES, TB->overlay, sizeof(TB->overlay));
    at = COMMON_BASE + DAT_PLAYER_OVERLAY_IMAGES;
    for (i = 0; i < 6; ++i, at += 4) {
        orig_read(at, rec, 4);
        picture_find(*(uint16_t *)(rec + 2), im);
        single(THING_OVERLAY + i, im);
    }
    /* four lists of three paths by address, then the paths */
    for (i = 0; i < 5; ++i) {
        at = COMMON_BASE + DAT_EFFECTS_DEBRIS_PATHS + PATHS * 6 + i * 19;
        orig_read(at, TB->debris_way[i], 19);
        for (j = 0; j < PATHS * 3; ++j) {
            orig_read(COMMON_BASE + DAT_EFFECTS_DEBRIS_PATHS + (j << 1), rec, 2);
            if (*(uint16_t *)rec == at)
                TB->debris_path[0][j] = i;
        }
    }
    for (i = 0; i < 4; ++i) {
        picture_get(PIC_EFFECTS_DEBRIS_1 + i, im);
        single(THING_DEBRIS + i, im);
    }
    picture_get(PIC_EFFECTS_ARROW_HERE, im);
    single(THING_HERE, im);
    picture_get(PIC_EFFECTS_ARROW, im);
    single(THING_ARROW, im);
    for (i = 0; i < 3; ++i) {
        picture_get(PIC_PANEL_TURBO_ICON_1 + i, im);
        single(THING_TURBO + i, im);
    }
    /* the target's face is before its colours in the stage's data */
    picture_find(orig_word(0x5CF0) - 160, im);
    single(THING_FACE, im);
    picture_get(PIC_FACES_TONY, im);
    single(THING_FACE + 1, im);
    picture_get(PIC_FACES_RAYMOND, im);
    single(THING_FACE + 2, im);
    thing_step = 2;
    for (i = 0; i < 6; ++i) {
        picture_get(PIC_EFFECTS_PERP_SMOKE_1 + i, im);
        thing_make(THING_PUFF + i, im, 1, size_one, 14);
    }
    for (i = 0; i < 6; ++i) {
        /* a list of size tables, two for each level of damage */
        orig_read(COMMON_BASE + DAT_EFFECTS_FIRE_LIST + (i << 1), &fire, 2);
        for (j = 0; j < 3; ++j, fire += 7) {
            orig_read(fire + 3, rec, 2);
            picture_find(*(uint16_t *)rec, &im[j]);
        }
        thing_make(THING_FIRE + i, im, 3, size_one, 14);
    }
    thing_step = 1;
}

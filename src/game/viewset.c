/* Bank gset: start-up, and the colours and the backdrop of a stage. */
#include <stdint.h>
#include <string.h>
#include <arch/zxn.h>

#include "copper/copper.h"
#include "sprite/sprite.h"
#include "game/game.h"
#include "game/sound.h"
#include "game/view.h"

/* The colours of a stage, RGB, 0 to 7 each: 0xRGB. */
typedef struct {
    uint16_t sky_top, sky_low;
    uint16_t ground_a, ground_b;
    uint16_t road;
    uint16_t line;
    uint16_t dirt_a, dirt_b;
} look_t;

/* The same daylight as the pictures of each stage are painted in. */
static const look_t looks[5] = {
    { 0x246, 0x567, 0x131, 0x141, 0x444, 0x666, 0x532, 0x642 },
    { 0x246, 0x567, 0x532, 0x542, 0x444, 0x665, 0x542, 0x653 },
    { 0x214, 0x743, 0x222, 0x223, 0x444, 0x656, 0x432, 0x543 },
    { 0x345, 0x566, 0x232, 0x242, 0x444, 0x666, 0x432, 0x543 },
    { 0x413, 0x752, 0x531, 0x632, 0x444, 0x765, 0x642, 0x753 }
};

#define SKY_FIRST     64            /* screen line of the playfield's top */
#define SKY_LINES     44
#define SKY_STEP      4

static uint16_t copper[(SKY_LINES / SKY_STEP) * 4 + 156 * 2 + 1];

/* `part` eighths of the way from a to b. */
static uint16_t mix(uint16_t a, uint16_t b, uint8_t part)
{
    uint16_t out = 0;
    uint8_t shift = 12, x, y;

    while (shift) {
        shift -= 4;
        x = (a >> shift) & 15;
        y = (b >> shift) & 15;
        out = (out << 4) | (uint8_t)((x * (uint8_t)(8 - part) + y * part + 4) >> 3);
    }
    return out;
}

/* 0xRGB as the two bytes of a palette entry: RRRGGGBB, then the last bit. */
static uint8_t pal_high(uint16_t c)
{
    return (uint8_t)(((c >> 8) & 7) << 5) | (uint8_t)(((c >> 4) & 7) << 2) | (uint8_t)((c & 7) >> 1);
}

static void colour(uint16_t n, uint16_t c)
{
    ZXN_NEXTREGA(REG_PALETTE_INDEX, (uint8_t)n);
    ZXN_NEXTREGA(REG_PALETTE_VALUE_16, pal_high(c));
    ZXN_NEXTREGA(REG_PALETTE_VALUE_16, (uint8_t)c & 1);
}

/* The copper's list: a sample for the DAC at each second line, for
 * sound.c, and between them a new sky colour at each SKY_STEP lines of the
 * sky. A block of sky is as long as two samples, so a pair of samples is
 * always inside one 256 bytes of the copper's memory. */
static void copper_make(const look_t *l)
{
    static run_t first[SOUND_RUNS];
    uint16_t *p = copper, line, at, c;
    uint8_t n = 0, start = 0, i, sky = 0;
    uint16_t from = tick_line + SOUND_AHEAD;
    run_t *r = first;

    from &= ~3U;
    if (from >= (uint16_t)frame_bytes * 4)
        from = 0;
    first[0].pairs = 0;
    for (line = 0; line < (uint16_t)frame_bytes * 4; line += 4) {
        if (line >= SKY_FIRST && sky < SKY_LINES / SKY_STEP) {
            c = mix(l->sky_top, l->sky_low, (uint8_t)((sky << 3) / (SKY_LINES / SKY_STEP - 1)));
            ++sky;
            *p++ = SP_COPPER_WAIT(line - 1, 40);
            *p++ = SP_COPPER_MOVE(REG_PALETTE_INDEX, COL_SKY);
            *p++ = SP_COPPER_MOVE(REG_PALETTE_VALUE_16, pal_high(c));
            *p++ = SP_COPPER_MOVE(REG_PALETTE_VALUE_16, c & 1);
            r->pairs |= 0x80;
        }
        at = (uint16_t)(p - copper) * 2 + 3;
        if (line == from || r->pairs >= 0x80 || (uint8_t)at < 8) {
            if (r->pairs & 0x7F) {
                r->pairs &= 0x7F;
                ++r;
                ++n;
            }
            r->pairs = 0;
        }
        if (line == from)
            start = n;
        if (!r->pairs) {
            r->high = (uint8_t)(at >> 8);
            r->low = (uint8_t)at;
        }
        ++r->pairs;
        *p++ = SP_COPPER_WAIT(line, 0);
        *p++ = SP_COPPER_MOVE(SAMPLE_REG, SAMPLE_REST_DAC);
        *p++ = SP_COPPER_WAIT(line + 2, 0);
        *p++ = SP_COPPER_MOVE(SAMPLE_REG, SAMPLE_REST_DAC);
    }
    ++n;
    *p++ = SP_COPPER_HALT;
    for (i = 0; i < n; ++i)
        sound_runs[i] = first[start + i < n ? start + i : start + i - n];
    sound_run_n = n;
    sp_copper_mode(SP_COPPER_STOP);
    sp_copper_load(0, copper, (uint16_t)(p - copper));
}

static void colours(void)
{
    const look_t *l = &looks[stage - 1];

    ZXN_NEXTREG(REG_PALETTE_CONTROL, RPC_SELECT_LAYER_2_PALETTE_0);
    colour(COL_ASPHALT, l->road);
    colour(COL_GROUND_A, l->ground_a);
    colour(COL_GROUND_B, l->ground_b);
    colour(COL_OUT_A, l->ground_a);
    colour(COL_OUT_B, l->ground_b);
    colour(COL_SKY, l->sky_low);
    colour(COL_WALL, 0x000);
    colour(COL_FRONT, 0x433);
    colour(COL_RED, 0x611);
    colour(COL_RED + 1, 0x533);
    colour(COL_WHITE, l->line);
    colour(COL_WHITE + 1, mix(l->line, l->road, 3));
    colour(COL_DIRT_A, l->dirt_a);
    colour(COL_DIRT_A + 1, mix(l->dirt_a, l->sky_low, 1));
    colour(COL_DIRT_B, l->dirt_b);
    colour(COL_DIRT_B + 1, mix(l->dirt_b, l->sky_low, 1));

    copper_make(l);
}

/* The backdrop, four times and more side by side, so that a row at any
 * offset is one copy. */
static void backdrop(void)
{
    picture_t im;
    uint8_t y, x, c;
    uint8_t *from, *to, *row;

    picture_find(STAGE_BASE, &im);
    /* and as a thing, for when it moves */
    thing_colours(&im);
    thing_begin(THING_BACKDROP, 0, 1);
    spr_x = 0;
    spr_bottom = 128;
    spr_w = im.w;
    spr_h = im.h;
    spr_flip = 0;
    sprite(&im);
    image_cut(im.w - 1, im.h);
    ZXN_WRITE_MMU2(im.page);
    ZXN_WRITE_MMU3(PAGE_BACKDROP);
    from = (uint8_t *)(WIN_A + im.at);
    to = (uint8_t *)WIN_B;
    back_solid = 0;
    for (y = 0; y < im.h; ++y) {
        row = to;
        ++back_solid;
        for (x = 0; x < 80; ++x) {
            c = *from++;
            if (c == PIC_TRANSPARENT) {
                c = COL_SKY;
                back_solid = 0;
            }
            *to++ = c;
        }
        memcpy(to, row, 256);
        to += 256;
    }
}

void *view_init(void)
{
    distances_make();
    bends_make();
    /* Sprites are over Layer 2 and under the tilemap, with sprite 0 on top
     * (bit 6). */
    sp_spr_layers_set(0x40 | RSLS_LAYER_PRIORITY_USL);
    sp_spr_transparency_set(PIC_TRANSPARENT);
    return 0;
}

/* Returns 1 when the RAM has no room for sizes view_step hundredths apart. */
void *view_stage(void)
{
    ZXN_WRITE_MMU3(PAGE_TABLES);
    colours();
    tiles_begin(view_step);
    player_make();
    scenery_make();
    backdrop();
    if (tiles_full)
        return (void *)1;
    sp_copper_mode(SP_COPPER_FRAME);
    return 0;
}

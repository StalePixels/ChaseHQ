/* Bank front: the monitoring screen before a stage. The set comes from the
 * original's list of tiles, the target's car appears on its screen from the
 * ground up, and Nancy reports on the radio. */
#include <stdint.h>
#include <string.h>
#include <arch/zxn.h>

#include "front/inside.h"

#define LAYOUT        (COMMON_BASE + DAT_BRIEFING_LAYOUT)
#define MESSAGES      (COMMON_BASE + DAT_BRIEFING_MESSAGES)
#define MESSAGE_N     4
#define TILE_FIRST    0x1F

#define CAR_X         104
#define CAR_BOTTOM    (PLAYFIELD_Y + 100)
#define CAR_ROWS      49
#define STAGE_HIDDEN  5             /* its car does not show */

#define METER_X       184
#define METER_1       ((uint8_t)(PLAYFIELD_Y + 64))
#define METER_2       ((uint8_t)(PLAYFIELD_Y + 80))
#define METER_CELLS   7

#define NOISE_STEPS   45

/* A buffer address of the original as a row of the playfield. */
static uint8_t row_of(uint8_t high, uint8_t low)
{
    return ((low & 0xE0) >> 1) | (high & 15);
}

static shape_t tiles;

/* --- the set ---------------------------------------------------------------*/

static void set_draw(void)
{
    uint16_t a = LAYOUT;
    uint8_t c, n, x = 0, y = 0, across = 1;

    while ((c = orig(a++)) != 0) {
        if (c >= 0xF0) {
            n = orig(a++);
            x = (uint8_t)(n & 31) << 3;
            y = row_of(c, n);
        } else if (c >= 0xE0) {
            across = c == 0xE1;
        } else if (c < 0xD0) {
            /* 0xD0 and up is the paper of the original; our tiles have their
             * colours */
            n = 1;
            if (c < TILE_FIRST) {
                n = c;
                c = orig(a++);
            }
            for (; n; --n) {
                shape_put(&tiles, x, PLAYFIELD_Y + y, (uint8_t)(c - TILE_FIRST) << 3, 8);
                if (across)
                    x += 8;
                else
                    y += 8;
            }
        }
    }
}

/* The words on the set, in the colour of the original's paper. */
static void words_draw(void)
{
    uint16_t a = MESSAGES;
    uint8_t i, ink, x, y, c, low;

    for (i = MESSAGE_N; i; --i) {
        ink = (orig(a) >> 3) & 7;
        low = orig(a + 1);
        x = (uint8_t)(low & 31) << 3;
        y = row_of(orig(a + 2), low);
        a += 5;
        do {
            c = orig(a++);
            char_put(x, PLAYFIELD_Y + y, c, 0, ink);
            x += 8;
        } while (!(c & 0x80));
    }
}

/* --- the meters ------------------------------------------------------------*/

#define METER_TILE    8

/* `green` cells of signal, and noise in red after them. */
static void meter_put(uint8_t y, uint8_t green)
{
    uint8_t row[8], i, r, k, c;
    const uint8_t *p;

    for (r = 0; r < 8; ++r) {
        for (i = 0; i < METER_CELLS; ++i) {
            ZXN_WRITE_MMU2(tiles.page);
            p = (const uint8_t *)(WIN_A + tiles.off + METER_TILE * 64 + (uint8_t)(r << 3));
            for (k = 0; k < 8; ++k) {
                c = p[k];
                if (c && i >= green)
                    c = c == 70 ? 38 : 36;          /* red for the green ones */
                row[k] = c;
            }
            row_put(METER_X + (i << 3), y + r, row, 8);
        }
    }
}

static uint8_t level[2];

/* A random walk from 0 to 7. */
static uint8_t meter_walk(uint8_t v)
{
    if (random() & 0x80)
        return v ? v - 1 : 0;
    return v < METER_CELLS ? v + 1 : v;
}

/* --- the screen ------------------------------------------------------------*/

void *briefing_show(void)
{
    static const uint16_t cars_of[5] = {
        PIC_STAGE1_TARGET_CAR_1, PIC_STAGE2_TARGET_CAR_1, PIC_STAGE3_TARGET_CAR_1,
        PIC_STAGE4_TARGET_CAR_1, PIC_STAGE5_TARGET_CAR_1
    };
    shape_t car;
    uint8_t n = front_arg, rows = 0, held = 1, fading = 1, leaving = 0, in, start = 0;

    data_page = DATA_STAGE;
    data_base = STAGE_BASE;
    screen_begin();
    files_map();
    load_palette(SET_COMMON, RPC_SELECT_LAYER_2_PALETTE_0);
    load_palette(SET_STAGE1 + n - 1, RPC_SELECT_LAYER_2_PALETTE_0);
    panel_score();
    shape_get(PIC_BRIEFING_TILES, &tiles);
    shape_get(cars_of[n - 1], &car);
    set_draw();
    words_draw();
    level[0] = level[1] = 0;
    meter_put(METER_1, 0);
    meter_put(METER_2, 0);
    fade_begin(0);
    playfield_show(1);
    radio_start(data_word(0x5D04));
    sound_open();

    for (;;) {
        steps_wait(PASS_STEPS);
        radio_pass();
        if (n != STAGE_HIDDEN && rows < CAR_ROWS) {
            ++rows;
            if (rows <= car.h)
                shape_put(&car, CAR_X, CAR_BOTTOM + 1 - rows, car.h - rows, 1);
        }
        level[0] = meter_walk(level[0]);
        level[1] = meter_walk(level[1]);
        meter_put(METER_1, level[0]);
        meter_put(METER_2, level[1]);
        if (fading) {
            fading = fade_pass();
            if (fading)
                continue;
            if (leaving)
                break;
        }
        if (leaving)
            continue;
        if (!radio_on) {
            leaving = 1;
            fading = 1;
            fade_begin(1);
            continue;
        }
        in = controls_read() & IN_GEAR;
        if (in && !held) {
            start = 1;
            break;
        }
        held = in;
    }
    playfield_show(!leaving);
    if (start) {
        radio_stop();
        speech_next = SPEECH_NOISE;
        for (in = 0; in < NOISE_STEPS / PASS_STEPS; ++in) {
            steps_wait(PASS_STEPS);
            radio_pass();
        }
    }
    sound_close();
    playfield_show(0);
    cells_clear();
    screen_end();
    return 0;
}

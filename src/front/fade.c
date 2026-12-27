/* The original's fades between scenes. A fade is a list of 8 x 8 patterns that
 * go black over the playfield. Here a pattern is one tile, in every cell of the
 * playfield, over the road and the sprites. */
#include <stdint.h>
#include <string.h>
#include <arch/zxn.h>

#include "front/inside.h"

#define ROW_FIRST     ROW_OF(PLAYFIELD_Y)       /* only its last row shows */
#define ROW_LAST      ROW_OF(191)

/* The patterns that are after the table on the disk. */
#define DAT_SQUARE    (DAT_FADES_TABLE + LEN_FADES_TABLE)
#define DAT_DIAMOND   (DAT_SQUARE + 40)

/* Where the start-up of the original copies two blocks of patterns to. */
#define COPY_DIAMOND  0xEA00U
#define COPY_SQUARE   0xEB00U

static uint8_t left;
static uint16_t at;
static int8_t by;

static const uint8_t *common(uint16_t dat)
{
    ZXN_WRITE_MMU2(DAT_PAGE(DATA_COMMON, dat));
    ZXN_WRITE_MMU3(DAT_PAGE(DATA_COMMON, dat) + 1);
    return (const uint8_t *)(WIN_A + DAT_OFS(dat));
}

/* Pattern bytes go up from the lowest row, and the playfield's first row is
 * the last one of a cell. */
static void tile_set(const uint8_t *from)
{
    uint8_t p[8], y, x, b, c;
    uint8_t *d;

    memcpy(p, from, 8);
    ZXN_WRITE_MMU3(PAGE_MAP);
    d = (uint8_t *)(DEFS + T_FADE_TOP * 32);
    memset(d, 0, 32);
    d += 32;
    for (y = 0; y < 8; ++y) {
        b = p[(uint8_t)(6 - y) & 7];
        for (x = 0; x < 4; ++x) {
            c = 0;
            if (b & 0x80)
                c = (uint8_t)(BLACK << 4);
            if (b & 0x40)
                c |= BLACK;
            b <<= 2;
            *d++ = c;
        }
    }
    memcpy(d - 36, d - 4, 4);
}

void fade_begin(uint8_t out)
{
    static const uint8_t full[8] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
    static const uint8_t none[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
    uint8_t n = random() & 3, row, col;
    uint8_t *cell;
    const uint8_t *p = common(DAT_FADES_TABLE + (uint8_t)((out ? n : n + 4) * 3));

    left = p[0];
    at = *(const uint16_t *)(p + 1);
    by = out ? 8 : -8;
    tile_set(out ? none : full);
    for (row = ROW_FIRST; row <= ROW_LAST; ++row) {
        cell = CELL(4, row);
        for (col = 32; col; --col) {
            *cell++ = row == ROW_FIRST ? T_FADE_TOP : T_FADE;
            *cell++ = A_TEXT;
        }
    }
}

uint8_t fade_pass(void)
{
    uint16_t dat;

    if (!left)
        return 0;
    if (!--left && by < 0) {
        /* the cells are free again */
        ZXN_WRITE_MMU3(PAGE_MAP);
        memset(CELL(0, ROW_FIRST), 0, (ROW_LAST - ROW_FIRST + 1) * (COLUMNS * 2));
        return 1;
    }
    if (left)
        at += by;
    dat = at - COMMON_BASE;
    if (at >= COPY_SQUARE)
        dat = DAT_SQUARE + (at - COPY_SQUARE);
    else if (at >= COPY_DIAMOND)
        dat = DAT_DIAMOND + (at - COPY_DIAMOND);
    tile_set(common(dat));
    return 1;
}

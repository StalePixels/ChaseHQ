/* Bank ghud: the pictures of the road: one row of 512 pixels for each width that a road
 * row can have, in two brightnesses for the bands along the road. The middle
 * of the road is at column 256, with ground on both sides. road.c copies the
 * part that is in view.
 *
 * Row t is for t rows under the horizon on flat road, where the road is
 * 3t + 7 pixels wide. A dirt track has a row for each second t. */
#include <stdint.h>
#include <string.h>
#include <arch/zxn.h>

#include "game/game.h"
#include "game/view.h"


static uint8_t noise_a, noise_b;

static uint8_t noise(void)
{
    noise_a = (uint8_t)(noise_a * 5 + 77);
    noise_b ^= (uint8_t)(noise_b << 3);
    noise_b ^= noise_b >> 5;
    noise_b ^= (uint8_t)(noise_b << 1);
    return noise_a ^ noise_b;
}

static void ground(uint8_t *p, uint16_t n, uint8_t band)
{
    memset(p, band ? COL_GROUND_B : COL_GROUND_A, n);
}

/* Far lines are thin, and not as bright. */
#define FAR           14

/* A road w wide with `lanes` lanes, in the middle of a row of `size` pixels. */
static void paved(uint8_t *p, uint16_t size, uint16_t w, uint8_t lanes, uint8_t t, uint8_t band)
{
    uint16_t left = (size >> 1) - (w >> 1);
    uint8_t pale = t < FAR, n, i, kerb;

    ground(p, size, band);
    kerb = 1 + t / 10;
    memset(p + left - kerb, band ? COL_WHITE + pale : COL_RED + pale, w + 2 * kerb);
    memset(p + left, COL_ASPHALT, w);
    n = edge_in[t];
    memset(p + left, COL_WHITE + pale, n);
    memset(p + left + w - n, COL_WHITE + pale, n);
    if (band)
        return;
    n = 1 + t / 28;
    for (i = 1; i < lanes; ++i)
        memset(p + left + w * i / lanes - (n >> 1), COL_WHITE + pale, n);
}

static void dirt(uint8_t *p, uint8_t t, uint8_t band)
{
    uint16_t w = 3 * t + 7, left = 256 - (w >> 1), at;
    uint8_t pale = t < FAR, base = band ? COL_DIRT_B : COL_DIRT_A, other = band ? COL_DIRT_A : COL_DIRT_B;
    uint8_t rut = 2 + t / 6, edge = 1 + t / 14;

    ground(p, 512, band);
    memset(p + left - edge, other + pale, w + 2 * edge);
    memset(p + left, base + pale, w);
    if (!pale) {
        for (at = noise() & 7; at < w; at += 5 + (noise() & 15))
            p[left + at] = other;
    }
    memset(p + left + (w >> 2), other + pale, rut);
    memset(p + left + w - (w >> 2) - rut, other + pale, rut);
}

/* The tables of a row: its picture has the high address byte `high` in a page,
 * and the road in it is w wide. */
static void row_set(uint8_t entry, uint8_t page, uint8_t high, uint16_t w)
{
    row_table[entry] = page;
    row_table[entry + 256] = (WIN_A >> 8) + high;
    row_table[entry + 512] = (uint8_t)(256 - (w >> 1));
    row_table[entry + 768] = (uint8_t)(w - (w >> 1));
    row_table[entry + 1024] = edge_in[(uint16_t)(w - 7) / 3];
}

/* The rows of a fork's roads. A copy can start up to 128 pixels before a row and
 * end up to 128 after it, and must find ground of the same band there. So the
 * rows of a band follow each other, with a row of ground before the first band,
 * one after the last, and one between them that is half of each. */
static void fork_rows_make(void)
{
    static const uint8_t pages[4] = PAGES_FORK;
    static const uint8_t from[4] = { 0, 0, FORK_GROUND >> 8, 0 };
    uint8_t n, t, part = 0, k = 0, high, entry;
    uint16_t w;
    uint8_t *p;

    for (n = 0; n != ROAD_ROWS / 2; ++n) {
        if (!k) {
            ZXN_WRITE_MMU2(pages[part]);
            p = (uint8_t *)(WIN_A + ((uint16_t)from[part] << 8));
            ground(p, 256, 0);
            p += (FORK_BAND * 256);
            ground(p, 128, 0);
            ground(p + 128, 128, 1);
            ground(p + (FORK_BAND * 256), 256, 1);
        }
        high = from[part] + 1 + k;
        t = (n << 1) + 1;
        w = (3 * t + 7) >> 1;
        p = (uint8_t *)(WIN_A + ((uint16_t)high << 8));
        paved(p, 256, w, 2, t, 0);
        paved(p + FORK_BAND * 256, 256, w, 2, t, 1);
        entry = FORK_ENTRY(n);
        row_table[entry] = pages[part];
        row_table[entry + 256] = (WIN_A >> 8) + high;
        row_table[entry + 512] = 128 - (uint8_t)(w >> 1);
        row_table[entry + 768] = 128 + (uint8_t)(w - (w >> 1));
        if (++k == FORK_BAND - 1) {
            k = 0;
            ++part;
        }
    }
}

void *road_rows_make(void)
{
    uint8_t *p;
    uint16_t w;
    uint8_t t, n, high;

    row_table = (uint8_t *)(((uint16_t)row_room + 255) & 0xFF00);
    noise_a = 11;
    noise_b = 57;
    for (t = 0; t != ROAD_ROWS; ++t) {
        edge_in[t] = 1 + (t >> 5);
        w = 3 * t + 7;
        high = (t & 7) << 2;
        row_set(t, PAGE_ROAD + (t >> 3), high, w);
        /* the darker band is the next 512 bytes */
        ZXN_WRITE_MMU2(PAGE_ROAD + (t >> 3));
        p = (uint8_t *)(WIN_A + ((uint16_t)high << 8));
        paved(p, 512, w, 4, t, 0);
        paved(p + 512, 512, w, 4, t, 1);
        /* two rows of a dirt track share a picture; its middle is in the same
         * place */
        n = t >> 1;
        high = (n & 7) << 2;
        row_set(ROW_SURFACE + t, PAGE_DIRT + (n >> 3), high, w);
        if (!(t & 1)) {
            ZXN_WRITE_MMU2(PAGE_DIRT + (n >> 3));
            p = (uint8_t *)(WIN_A + ((uint16_t)high << 8));
            dirt(p, t, 0);
            dirt(p + 512, t, 1);
        }
    }
    /* ground with no road in it, for each band */
    ZXN_WRITE_MMU3(PAGE_GROUND);
    ground((uint8_t *)WIN_B, 256, 0);
    ground((uint8_t *)(WIN_B + 256), 256, 1);
    /* a row of sky, for the rows above the backdrop */
    memset((uint8_t *)(WIN_B + SKY_ROW), COL_SKY, 256);
    fork_rows_make();
    /* the front of a tunnel: blocks with a joint around them */
    ZXN_WRITE_MMU3(PAGE_SOUND);
    p = (uint8_t *)(WIN_B + FRONT_ROWS);
    memset(p, COL_WALL, 256);
    memset(p + 256, COL_FRONT, 768);
    for (w = 256; w < 1024; w += 8)
        p[w] = COL_WALL;
    return 0;
}

/* The distance tables of project.c. */
#include <stdint.h>
#include <arch/zxn.h>

#include "game/game.h"
#include "game/view.h"

/* Rows under the horizon on flat road, 8.8, i / ZPARTS segments ahead. */
static uint16_t height(uint16_t i)
{
    return (uint16_t)(5655757UL / (i + 223) - 819);
}

void distances_make(void)
{
    uint16_t i, h, n;

    recip[1] = 65535;
    for (i = 2; i < 129; ++i)
        recip[i] = (uint16_t)(65536UL / i);
    ZXN_WRITE_MMU3(PAGE_TABLES);
    for (i = 0; i < ZTABLE; ++i) {
        h = height(i);
        n = height(i + ZPARTS);
        TB->height[i] = h;
        TB->shrink[i] = (uint16_t)(((uint32_t)(h - n) << 16) / h);
    }
    TB->height[ZTABLE] = height(ZTABLE);
    for (i = 0; i < ZPARTS; ++i) {
        h = height(ZPARTS - i);
        TB->shrink_near[i] = h < 24576 ? (uint16_t)(((uint32_t)(24576 - h) << 16) / 24576) : 0;
    }
}

/* The original's vanishing points. The far ones are off the playfield by more
 * than a road can show, so they stop at BEND_MOST. */
#define BEND_MOST     1900

void bends_make(void)
{
    uint8_t i;
    uint16_t v;

    ZXN_WRITE_MMU2(PAGE_COMMON_TOP);
    for (i = 0; i < BENDS; ++i) {
        v = ((const uint16_t *)(WIN_A + DAT_OFS(DAT_ROAD_BEND_IN)))[i];
        TB->bend[i] = (int16_t)((v > BEND_MOST ? BEND_MOST : v) << 4);
    }
    for (i = 0; i < BENDS - 1; ++i)
        TB->bend_by[i] = TB->bend[i + 1] - TB->bend[i];
}

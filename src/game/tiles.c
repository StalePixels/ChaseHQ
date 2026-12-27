/* Making the sprite tiles of a stage (view.h).
 *
 * Each image is drawn on the hidden playfield, which is empty and is the
 * canvas, and image_cut takes it off in tiles. A thing with up to 15 colours
 * gets 4-bit tiles, and things share their 16 colours of the sprite palette
 * when they fit. A thing with more colours gets 8-bit tiles. */
#include <stdint.h>
#include <string.h>
#include <arch/zxn.h>

#include "game/game.h"
#include "game/view.h"

#define CLEAR         PIC_TRANSPARENT
#define NIBBLE_CLEAR  (PIC_TRANSPARENT & 15)
#define GROUPS        16

uint16_t sizes[SIZES_MAX];
uint8_t size_one, size_count;
uint8_t tiles_full;

static const uint8_t pages[] = TILE_PAGES;
static uint8_t page_n;                  /* in pages[] */
static uint8_t at;                      /* the next free place / 128 */
static uint16_t image_at;               /* the next image, at WIN_B */
static uint16_t image_n;
static uint8_t canvas;                  /* its first page */

static uint8_t seen[256];               /* colours of the thing */
static uint8_t wide_of[256];            /* sprite colour of a Layer 2 one, 0 none */
static uint8_t wide_n;
static uint8_t group[GROUPS][16];       /* the Layer 2 colours of a group */
static uint8_t group_n[GROUPS];
static uint8_t group_first;             /* groups are used from the last down */
static uint8_t map_room[511];
static uint8_t *map;                    /* 256 of them, from a multiple of 256 */
static thing_t *thing;

/* Copies a colour from Layer 2's palette to the sprites'. */
static void colour_copy(uint8_t from, uint8_t to)
{
    uint8_t high, low;

    ZXN_NEXTREG(REG_PALETTE_CONTROL, RPC_SELECT_LAYER_2_PALETTE_0);
    ZXN_NEXTREGA(REG_PALETTE_INDEX, from);
    high = ZXN_READ_REG(REG_PALETTE_VALUE_8);
    low = ZXN_READ_REG(REG_PALETTE_VALUE_16);
    ZXN_NEXTREG(REG_PALETTE_CONTROL, RPC_SELECT_SPRITES_PALETTE_0);
    ZXN_NEXTREGA(REG_PALETTE_INDEX, to);
    ZXN_NEXTREGA(REG_PALETTE_VALUE_16, high);
    ZXN_NEXTREGA(REG_PALETTE_VALUE_16, low & 1);
    ZXN_NEXTREG(REG_PALETTE_CONTROL, RPC_SELECT_LAYER_2_PALETTE_0);
}

/* Sizes go down by `step` in a hundred. */
void tiles_begin(uint8_t step)
{
    uint32_t s = HEIGHT_ONE;
    uint8_t i, k;

    size_one = 0;
    while (s * (100 + step) / 100 < 94UL * 256) {
        s = s * (100 + step) / 100;
        ++size_one;
    }
    for (i = 0; i < SIZES_MAX && s > 2700; ++i) {
        sizes[i] = i == size_one ? HEIGHT_ONE : (uint16_t)s;
        s = s * 100 / (100 + step);
    }
    size_count = i;
    /* the nearest size for each half row */
    k = 0;
    for (i = SCALE_ROWS * 2; i; --i) {
        while (k + 1 < size_count && (uint16_t)((sizes[k] >> 1) + (sizes[k + 1] >> 1)) > (uint16_t)(i - 1) << 7)
            ++k;
        TB->size_of[i - 1] = k;
    }

    page_n = 0;
    at = 0;
    image_at = WIN_B;
    image_n = 0;
    tiles_full = 0;
    wide_n = 0;
    memset(wide_of, 0, sizeof(wide_of));
    memset(group_n, 0, sizeof(group_n));
    group_first = GROUPS;
    map = (uint8_t *)(((uint16_t)map_room + 255) & 0xFF00);

    canvas = (uint8_t)(ZXN_READ_REG(REG_LAYER_2_SHADOW_RAM_PAGE) << 1) + 2;
    for (i = 0; i < 4; ++i) {
        ZXN_WRITE_MMU2(canvas + i);
        memset((uint8_t *)WIN_A, CLEAR, 0x2000);
    }
    memset(seen, 0, sizeof(seen));
}

void canvas_row(uint8_t y, uint8_t c)
{
    ZXN_WRITE_MMU2(canvas + (y >> 5));
    memset((uint8_t *)(WIN_A + ((uint16_t)(y & 31) << 8)), c, 16);
}

/* The colours of a picture that the next thing uses. */
void thing_colours(const picture_t *im)
{
    const uint8_t *p = (const uint8_t *)(WIN_A + im->at);
    uint16_t n = (uint16_t)im->w * im->h;

    ZXN_WRITE_MMU2(im->page);
    while (n--)
        seen[*p++] = 1;
}

/* How many of the colours seen are not in a group. */
static uint8_t missing(uint8_t g)
{
    uint8_t i = 0, n = 0, k;

    do {
        if (seen[i]) {
            for (k = 0; k < 16; ++k) {
                if (group[g][k] == i)
                    break;
            }
            if (k == 16)
                ++n;
        }
    } while (++i);
    return n;
}

/* The groups hold CLEAR where they have no colour yet. */
static uint8_t group_find(uint8_t n)
{
    uint8_t g;

    for (g = group_first; g < GROUPS; ++g) {
        if (group_n[g] + missing(g) <= 15)
            return g;
    }
    if (n > 15 || ((uint16_t)group_first << 4) <= (uint16_t)wide_n + 16)
        return GROUPS;
    --group_first;
    memset(group[group_first], CLEAR, 16);
    return group_first;
}

void thing_begin(uint8_t t, uint8_t first, uint8_t n)
{
    uint8_t i, g, k, count = 0;

    thing = &TB->things[t];
    thing->first = first;
    thing->n = n;
    thing->image = image_n;

    seen[CLEAR] = 0;
    i = 0;
    do {
        count += seen[i];
    } while (++i);
    g = count > 15 ? GROUPS : group_find(count);
    if (g < GROUPS) {
        thing->wide = 0;
        thing->palette = (uint8_t)(g << 4);
        i = 0;
        do {
            if (!seen[i])
                continue;
            for (k = 0; k < 16 && group[g][k] != i; ++k)
                ;
            if (k == 16) {
                for (k = 0; k == NIBBLE_CLEAR || group[g][k] != CLEAR; ++k)
                    ;
                group[g][k] = i;
                ++group_n[g];
                colour_copy(i, (uint8_t)(g << 4) | k);
            }
            map[i] = k;
        } while (++i);
        map[CLEAR] = NIBBLE_CLEAR;
    } else {
        thing->wide = 1;
        thing->palette = 0;
        i = 0;
        do {
            if (!seen[i])
                continue;
            if (!wide_of[i]) {
                wide_of[i] = ++wide_n;
                colour_copy(i, wide_n);
            }
            map[i] = wide_of[i];
        } while (++i);
        map[CLEAR] = CLEAR;
    }
    memset(seen, 0, sizeof(seen));
}

/* Takes 16 x 16 pixels off the canvas at `from` and writes them as a 4-bit
 * tile. Returns 0 when they are all clear. */
static const uint8_t *cut_from;
static uint8_t *cut_to;

static uint8_t cut_narrow(void) __naked __preserves_regs(iyl,iyh)
{
__asm
    push ix
    ld ixl,0                    ; not 0 when a pixel is not clear
    ld hl,(_cut_from)
    ld de,(_cut_to)
    ld bc,(_map)
    ld a,16
cut_narrow_row:
    push af
    push hl
    REPT 8
    ld c,(hl)
    ld (hl),0xE3
    inc l
    ld a,(bc)
    swapnib
    ld ixh,a
    ld c,(hl)
    ld (hl),0xE3
    inc l
    ld a,(bc)
    or a,ixh
    ld (de),a
    inc de
    xor a,0x33
    or a,ixl
    ld ixl,a
    ENDR
    pop hl
    inc h
    pop af
    dec a
    jp nz,cut_narrow_row
    ld a,ixl
    ld l,a
    pop ix
    ret
__endasm;
}

/* The same for an 8-bit tile. */
static uint8_t cut_wide(void) __naked __preserves_regs(iyl,iyh)
{
__asm
    push ix
    ld ixl,0
    ld hl,(_cut_from)
    ld de,(_cut_to)
    ld bc,(_map)
    ld a,16
cut_wide_row:
    push af
    push hl
    REPT 16
    ld c,(hl)
    ld (hl),0xE3
    inc l
    ld a,(bc)
    ld (de),a
    inc de
    xor a,0xE3
    or a,ixl
    ld ixl,a
    ENDR
    pop hl
    inc h
    pop af
    dec a
    jp nz,cut_wide_row
    ld a,ixl
    ld l,a
    pop ix
    ret
__endasm;
}

/*
static uint8_t cut_narrow(void)
{
    uint8_t x, y, any = 0;
    uint8_t *p = cut_from;

    for (y = 0; y < 16; ++y, p += 256) {
        for (x = 0; x < 16; x += 2) {
            *cut_to = (map[p[x]] << 4) | map[p[x + 1]];     // cut_wide: map[p[x]]
            any |= *cut_to++ ^ 0x33;
            p[x] = p[x + 1] = CLEAR;
        }
    }
    return any;
}
*/

/* The next image of the thing: w by h pixels of the canvas, from its bottom
 * left corner. */
void image_cut(uint8_t w, uint8_t h)
{
    static uint8_t out[3 + 4 * 72];
    uint8_t *p = out + 3;
    uint8_t x, y, n = 0, size = thing->wide & 1 ? 2 : 1, any;
    uint16_t bytes;

    if (image_n >= IMAGES || tiles_full) {
        tiles_full = 1;
        return;
    }
    if (h > 128)
        h = 128;
    /* rounding can put a pixel just outside */
    for (y = 0; y < 8 && (y << 4) <= h; ++y) {
        for (x = 0; (x << 4) <= w; ++x) {
            if (n == 72)
                break;
            if (at + size > 64) {
                at = 0;
                ++page_n;
            }
            if (page_n >= sizeof(pages)) {
                tiles_full = 1;
                ZXN_WRITE_MMU3(PAGE_TABLES);
                return;
            }
            ZXN_WRITE_MMU2(canvas + ((7 - y) >> 1));
            ZXN_WRITE_MMU3(pages[page_n]);
            cut_from = (const uint8_t *)(WIN_A + (((7 - y) & 1) ? 0x1000 : 0) + (x << 4));
            cut_to = (uint8_t *)(WIN_B + ((uint16_t)at << 7));
            any = size == 2 ? cut_wide() : cut_narrow();
            if (any) {
                *p++ = (uint8_t)(y << 4) | x;
                *p++ = pages[page_n];
                *p++ = at;
                *p++ = NO_SLOT;
                at += size;
                ++n;
            }
        }
    }
    out[0] = n;
    out[1] = w;
    out[2] = h;
    bytes = (uint16_t)(p - out);
    if (image_at + bytes > WIN_B + 0x2000) {
        tiles_full = 1;
    } else {
        ZXN_WRITE_MMU3(PAGE_IMAGES);
        memcpy((uint8_t *)image_at, out, bytes);
        ZXN_WRITE_MMU3(PAGE_TABLES);
        TB->images[image_n] = image_at;
        ++image_n;
        image_at += bytes;
    }
    ZXN_WRITE_MMU3(PAGE_TABLES);
}

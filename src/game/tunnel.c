/* Bank game: the ends of a tunnel. Its front is a wall with an opening as wide
 * as the road, at the start of a segment. From outside, the front hides what is
 * beside and above the opening. From inside, the same is true of the far end,
 * and the tunnel's own wall is around it.
 *
 * What is beyond the end is drawn only in the opening: the road by road.c, and
 * the wall or the sky over it here. The front and the walls around the opening
 * do not move on the screen. So they stay in each Layer 2 from one picture to
 * the next, and only what the opening leaves is drawn again.
 *
 * tunnel_find runs before the road is drawn and tunnel_draw after it. */
#include <stdint.h>
#include <string.h>
#include <arch/zxn.h>

#include "game/game.h"

/* In rows: the foot of the end, the top of its opening, and that of the front.
 * In pixels: the opening. */
typedef struct {
    uint8_t on;
    int16_t base, low, high;
    int16_t left, right;
} end_t;
static end_t now, was[2];           /* and what each Layer 2 has */
static uint8_t looked_at = 0xFF;    /* ring_at of the last search */
static uint8_t inside_rows = 0xFF;  /* what rows OUT_ROWS are for */

#define TUNNEL(lanes) (((lanes) & LANE_FORK) == 0x41)

static int16_t clip(int16_t v, int16_t top)
{
    return v < 0 ? 0 : v > top ? top : v;
}

void *tunnel_find(void)
{
    uint8_t d, i = ring_at;
    int16_t x, y;
    uint16_t w, s;

    if (!tunnel_end && i == looked_at)
        return 0;                               /* the same segments again */
    looked_at = i;
    tunnel_end = 0;
    /* One segment early, at both ends: what is beyond an end so near fills the
     * picture, and as a window it costs more than a whole one. */
    in_tunnel = TUNNEL(ring_lanes[(i + 1) & RING_MASK]);
    if (in_tunnel != inside_rows) {
        inside_rows = in_tunnel;
        ZXN_WRITE_MMU3(PAGE_GROUND);
        memset((uint8_t *)(WIN_B + OUT_ROWS), COL_OUT_A, 256);
        memset((uint8_t *)(WIN_B + WALL_ROW), in_tunnel ? COL_OUT_B : COL_WALL, 256);
    }
    for (d = 1; d <= DEPTHS; ++d) {
        i = (i + 1) & RING_MASK;
        if (TUNNEL(ring_lanes[i]) != in_tunnel)
            break;
    }
    if (d > DEPTHS) {
        was[0].on = was[1].on = 0;
        return 0;
    }
    tunnel_end = d;
    x = proj_x[d];
    w = (uint16_t)proj_w[d];
    now.left = clip((x - (int16_t)w) >> 4, 256);
    now.right = clip((x - (int16_t)(w >> 2)) >> 4, 256);
    s = proj_s[d] >> 4;                         /* 1/16 rows */
    y = proj_y[d];
    now.low = clip(y - (int16_t)((s + (s >> 2)) >> 4), 128);
    now.high = in_tunnel ? 0 : clip(y - (int16_t)((s + (s >> 1) + (s >> 3)) >> 4), 128);
    now.base = clip(y > proj_clip[d] ? proj_clip[d] : y, 128);
    if (now.low > now.base)
        now.low = now.base;
    if (now.high > now.low)
        now.high = now.low;
    tunnel_left = now.left;
    tunnel_right = now.right;
    tunnel_low = (uint8_t)now.low;
    tunnel_high = (uint8_t)now.high;
    return 0;
}

static uint8_t rect_x, rect_w;      /* w 0 is 256 */
static uint8_t rect_y, rect_n;      /* the row under it, and rows */
static uint8_t rect_from, rect_rows; /* high byte of its row of pixels, and 3 for
                                       four of them, or 0 */

/* Fills rows upwards with the zxnDMA, from the page at WIN_B. */
static void rect(void) __naked __preserves_regs(iyl,iyh)
{
__asm
    ld a,(_rect_n)
    or a,a
    ret z
    ld b,a
    ld a,(_rect_y)
    ld c,a
    dec a
    cp a,64
    ld a,0x8B                   ; Layer 2, the lower half of the playfield
    jr nc,rect_half
    ld a,0x4B
rect_half:
    push bc
    ld bc,0x123B
    out (c),a
    pop bc
rect_next:
    dec c
    ld a,c
    cp a,63
    jr nz,rect_row
    push bc
    ld bc,0x123B
    ld a,0x4B
    out (c),a
    pop bc
rect_row:
    ld a,0x7D
    out (0x6B),a
    ld a,(_rect_x)              ; the pattern stays where it is
    out (0x6B),a
    ld a,(_rect_rows)
    and a,c
    ld hl,_rect_from
    add a,(hl)
    out (0x6B),a
    ld a,(_rect_w)
    out (0x6B),a
    or a,a
    ld a,0
    jr nz,rect_length
    inc a
rect_length:
    out (0x6B),a
    ld a,0xAD
    out (0x6B),a
    ld a,(_rect_x)
    out (0x6B),a
    ld a,c
    and a,63
    out (0x6B),a
    ld a,0xCF
    out (0x6B),a
    ld a,0x87
    out (0x6B),a
    djnz rect_next
    ret
__endasm;
}

/*
static void rect(void)
{
    uint8_t n;

    for (n = 0; n < rect_n; ++n) {
        --rect_y;
        memcpy(row rect_y of the hidden Layer 2 + rect_x,
               (uint8_t *)((rect_from + (rect_y & rect_rows)) << 8) + rect_x, rect_w);
    }
}
*/

/* Copies rows upwards from rect_at in the page at WIN_B, from rows that are
 * rect_step apart. */
static uint16_t rect_at, rect_step;

static void rect_copy(void) __naked __preserves_regs(iyl,iyh)
{
__asm
    ld a,(_rect_n)
    or a,a
    ret z
    push ix
    ld ixl,a
    ld a,(_rect_y)
    ld c,a
    dec a
    cp a,64
    ld a,0x8B                   ; Layer 2, the lower half of the playfield
    jr nc,rect_copy_half
    ld a,0x4B
rect_copy_half:
    push bc
    ld bc,0x123B
    out (c),a
    pop bc
    ld hl,(_rect_at)
    ld de,(_rect_step)
rect_copy_next:
    dec c
    ld a,c
    cp a,63
    jr nz,rect_copy_row
    push bc
    ld bc,0x123B
    ld a,0x4B
    out (c),a
    pop bc
rect_copy_row:
    ld a,0x7D
    out (0x6B),a
    ld a,l
    out (0x6B),a
    ld a,h
    out (0x6B),a
    ld a,(_rect_w)
    out (0x6B),a
    or a,a
    ld a,0
    jr nz,rect_copy_length
    inc a
rect_copy_length:
    out (0x6B),a
    ld a,0xAD
    out (0x6B),a
    ld a,(_rect_x)
    out (0x6B),a
    ld a,c
    and a,63
    out (0x6B),a
    ld a,0xCF
    out (0x6B),a
    ld a,0x87
    out (0x6B),a
    or a,a
    sbc hl,de
    dec ixl
    jr nz,rect_copy_next
    pop ix
    ret
__endasm;
}

/*
static void rect_copy(void)
{
    uint8_t n;

    for (n = 0; n < rect_n; ++n) {
        --rect_y;
        memcpy(row rect_y of the hidden Layer 2 + rect_x, (uint8_t *)rect_at, rect_w);
        rect_at -= rect_step;
    }
}
*/

/* The part from x0 to x1 of the rows from top to bottom, the last ones not
 * among them. */
static void fill(int16_t x0, int16_t x1, int16_t top, int16_t bottom)
{
    if (x0 >= x1 || top >= bottom)
        return;
    rect_x = (uint8_t)x0;
    rect_w = (uint8_t)(x1 - x0);
    rect_y = (uint8_t)bottom;
    rect_n = (uint8_t)(bottom - top);
    rect();
}

/* All of the front in some rows. */
static void around(int16_t top, int16_t bottom)
{
    int16_t low = now.low;

    if (low < top)
        low = top;
    if (low > bottom)
        low = bottom;
    fill(0, 256, top, low);
    fill(0, now.left, low, bottom);
    fill(now.right, 256, low, bottom);
}

static int16_t most(int16_t a, int16_t b)
{
    return a > b ? a : b;
}

static int16_t least(int16_t a, int16_t b)
{
    return a < b ? a : b;
}

void *tunnel_draw(void)
{
    end_t *old = &was[ZXN_READ_REG(REG_LAYER_2_SHADOW_RAM_PAGE) == L2_BANK];
    int16_t top, bottom, y;

    if (!tunnel_end)
        return 0;
    /* over the road, in the opening */
    top = least(proj_clip[DEPTHS], now.base);
    if (top > now.low && now.right > now.left) {
        ZXN_WRITE_MMU3(PAGE_GROUND);
        if (!in_tunnel) {
            rect_from = (WIN_B + WALL_ROW) >> 8;
            rect_rows = 0;
            fill(now.left, now.right, now.low, top);
        } else {
            /* the sky, and the backdrop from row y on */
            y = 127 - (backdrop_y >> 8);
            y = most(y, top) - 24;
            rect_from = (WIN_B + SKY_ROW) >> 8;
            rect_rows = 0;
            fill(now.left, now.right, now.low, least(y, top));
            bottom = most(y, now.low);
            if (bottom < top) {
                ZXN_WRITE_MMU3(PAGE_BACKDROP);
                rect_x = (uint8_t)now.left;
                rect_w = (uint8_t)(now.right - now.left);
                rect_y = (uint8_t)top;
                rect_n = (uint8_t)(top - bottom);
                rect_step = 336;
                rect_at = WIN_B + (uint16_t)(uint8_t)(top - 1 - y) * 336 + backdrop_x + now.left;
                rect_copy();
            }
        }
    }
    /* the front, or the wall. In the tunnel, ground has the wall's colour. */
    if (in_tunnel) {
        ZXN_WRITE_MMU3(PAGE_GROUND);
        rect_from = WIN_B >> 8;
        rect_rows = 0;
    } else {
        ZXN_WRITE_MMU3(PAGE_SOUND);
        rect_from = (WIN_B + FRONT_ROWS) >> 8;
        rect_rows = 3;
    }
    if (!old->on || (tunnel_fresh && !in_tunnel)) {
        around(in_tunnel ? now.low : now.high, now.base);
    } else {
        around(now.high, least(now.base, old->high));
        /* the road in front of the end was here */
        around(most(now.high, old->base), now.base);
        top = most(most(now.high, old->high), old->low);
        bottom = least(now.base, old->base);
        /* where the old opening was over the new one, and beside it */
        fill(old->left, old->right, top, least(now.low, bottom));
        top = most(top, now.low);
        fill(old->left, least(now.left, old->right), top, bottom);
        fill(most(now.right, old->left), old->right, top, bottom);
    }
    memcpy(old, &now, sizeof(now));
    old->on = 1;
    tunnel_fresh = 0;
    IO_123B = 0x02;
    return 0;
}

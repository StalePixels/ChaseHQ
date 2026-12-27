/* What stands beside the road and drives on it, from the nearest to the
 * farthest. */
#include <stdint.h>
#include <string.h>
#include <arch/zxn.h>

#include "game/game.h"
#include "game/view.h"

/* A car, an obstacle or a stone with its left edge at x and its wheels on row
 * y, s rows from the horizon. */
static void model_put(uint8_t n, int16_t x, int16_t y, uint16_t s, uint8_t flip)
{
    thing_x = x;
    thing_y = y;
    thing_flip = flip;
    thing_put(n, SIZE_AT(s));
}

/* What is at each distance: 1 for a car or an obstacle. */
static uint8_t here[DEPTHS + 1];

/* Marks the distances that have a speck. */
static void specks_find(void) __naked __preserves_regs(iyl,iyh)
{
__asm
    ld a,(_ring_at)
    ld c,a
    ld de,_here+1
    ld b,20                     ; DEPTHS - 1
specks_next:
    ld a,c
    and a,31
    ld c,a
    inc c
    add a,a
    ld hl,_specks
    add hl,a
    ld a,(hl)
    or a,a
    jr z,specks_none
    ld a,(de)
    or a,2
    ld (de),a
specks_none:
    inc de
    djnz specks_next
    ret
__endasm;
}

/*
static void specks_find(void)
{
    uint8_t d;

    for (d = 1; d < DEPTHS; ++d) {
        if (specks[(uint8_t)(ring_at + d - 1) & RING_MASK].model)
            here[d] |= 2;
    }
}
*/

/* The next distance from d on that has something at it, or DEPTHS. */
static uint8_t next_depth(uint8_t d) __naked __z88dk_fastcall __preserves_regs(iyl,iyh)
{
    (void)d;
__asm
    ld c,l                      ; c = d
    ld a,(_ring_at)
    add a,c
    dec a
    ld b,a                      ; b = its entry in the ring
next_depth_loop:
    ld a,c
    cp a,21                     ; DEPTHS
    jr nc,next_depth_end
    ld a,b
    and a,31
    ld b,a
    ld hl,_ring_left
    add hl,a
    ld e,(hl)
    ld hl,_ring_right
    add hl,a
    ld a,e
    or a,(hl)
    ld e,a
    ld hl,_here
    ld a,c
    add hl,a
    ld a,e
    or a,(hl)
    jr nz,next_depth_end
    inc b
    inc c
    jr next_depth_loop
next_depth_end:
    ld l,c
    ret
__endasm;
}

/*
static uint8_t next_depth(uint8_t d)
{
    uint8_t i;

    for (; d < DEPTHS; ++d) {
        i = (ring_at + d - 1) & RING_MASK;
        if (ring_left[i] | ring_right[i] | here[d])
            break;
    }
    return d;
}
*/

/* Beside boundary d, beyond the end of a tunnel or before it: 1 when the front
 * or the wall hides the objects. Lights are high on the wall. */
static uint8_t end_hides(uint8_t d) __z88dk_fastcall
{
    static uint8_t beyond;
    static int16_t left;

    beyond = d > tunnel_end;
    left = beside_lefts ? beside_lefts[d] : proj_x[d] - proj_w[d];
    if (beyond && ((left >> 4) < tunnel_left + 4 || (beside_rights[d] >> 4) >= tunnel_right - 4))
        return 1;
    if (beyond != in_tunnel)
        beside_up = (uint8_t)(proj_s[d] >> 8) - (uint8_t)(proj_s[d] >> 10);
    return 0;
}

/* The objects beside boundary d, entry i of the ring. */
static void roadside_place(uint8_t d, uint8_t i) __naked __z88dk_callee __preserves_regs(iyl,iyh)
{
    (void)d;
    (void)i;
__asm
    pop hl
    pop de                      ; e = d
    push de
    push hl
    ld a,(_fork_seen)
    or a,a
    jr z,roadside_road
    ld a,(_fork_depth)
    cp a,e
    jr nc,roadside_road
    ld hl,_gore_right
    ld bc,_road_middle          ; gore_left
    jr roadside_edges
roadside_road:
    ld a,e
    dec a
    ld hl,_kinds
    add hl,a
    ld a,(hl)
    or a,a
    jr z,roadside_whole
    ld hl,_closed_right
    ld bc,_closed_left
    jr roadside_edges
roadside_whole:
    ld hl,_proj_x
    ld bc,0
roadside_edges:
    ld (_beside_rights),hl
    ld (_beside_lefts),bc
    xor a,a
    ld (_beside_up),a
    ld a,(_tunnel_end)
    or a,a
    jr nz,roadside_end
    ld a,(_in_tunnel)
    or a,a
    jp z,_beside_put            ; with the same arguments
    ; a light, three quarters of the rows from the horizon up
    ld a,e
    add a,a
    inc a
    ld hl,_proj_s
    add hl,a
    ld a,(hl)
    ld l,a
    srl a
    srl a
    neg
    add a,l
    ld (_beside_up),a
    jp _beside_put
roadside_end:
    ld l,e
    call _end_hides
    ld a,l
    or a,a
    jp z,_beside_put
    pop hl
    pop de
    jp (hl)
__endasm;
}

/*
static void roadside_place(uint8_t d, uint8_t i)
{
    beside_rights = proj_x;
    beside_lefts = 0;
    if (fork_seen && d - 1 >= fork_depth) {
        beside_rights = gore_right;
        beside_lefts = gore_left;
    } else if (kinds[d - 1]) {
        beside_rights = closed_right;
        beside_lefts = closed_left;
    }
    beside_up = 0;
    if (tunnel_end ? end_hides(d) : 0)
        return;
    if (!tunnel_end && in_tunnel)
        beside_up = (uint8_t)(proj_s[d] >> 8) - (uint8_t)(proj_s[d] >> 10);
    beside_put(d, i);
}
*/

/* The helicopter, and its shadow on the road at a fixed distance. */
#define SHADOW_X      8             /* columns left of the cabin */
#define CABIN_X       16            /* column of it in the picture */

static void helicopter_place(void)
{
    uint8_t clip = thing_clip, frame = passes & 1;

    thing_flip = 0;
    thing_clip = 128;
    thing_x = (heli_x >> 5) - CABIN_X;
    thing_y = 128 - heli_y;
    thing_put(THING_HELI + frame, 0);
    thing_clip = clip;
    thing_x += CABIN_X - SHADOW_X;
    thing_y = proj_y[HELI_DEPTH] - mulhi(proj_y[HELI_DEPTH] - proj_y[HELI_DEPTH + 1], (uint16_t)road_frac << 8);
    thing_put(THING_HELI + 2 + frame, 0);
}

void scene_place(void)
{
    uint8_t d, i, r;
    car_t *c;
    speck_t *k;
    int16_t x;

    memset(here, 0, sizeof(here));
    for (r = CARS, c = cars; r; --r, ++c) {
        if (c->seen)
            here[(uint8_t)c->dist] = 1;
    }
    if (specks_out)
        specks_find();
    if (helicopter)
        here[HELI_DEPTH] |= 4;
    d = 1;
    while ((d = next_depth(d)) < DEPTHS) {
        if (here[d] & 1) {
            thing_clip = (uint8_t)proj_clip[d - 1];
            for (r = 0, c = cars; r < CARS; ++r, ++c) {
                if (c->seen && (uint8_t)c->dist == d &&
                    !(tunnel_end && d > tunnel_end && (c->x < tunnel_left - 4 || c->x > tunnel_right - 8))) {
                    if (!r)
                        target_place(c->s);
                    model_put(c->model, c->x, c->y - c->wobble, c->s, c->upside_down ? FLIP_OVER : 0);
                }
            }
        }
        thing_clip = (uint8_t)proj_clip[d];
        i = (uint8_t)(ring_at + d - 1) & RING_MASK;
        if (ring_left[i] | ring_right[i]) {
            roadside_place(d, i);
            if (ring_left[i] == SUPPORT && beams)
                overhead(d);
        }
        if (here[d] & 4)
            helicopter_place();
        if (here[d] & 2) {
            k = &specks[i];
            x = (proj_x[d] - proj_w[d] + mulhi(proj_w[d], (uint16_t)k->across << 8)) >> 4;
            model_put(k->model, x, proj_y[d], proj_s[d], 0);
        }
        ++d;
    }
}

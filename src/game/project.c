/* Bank game: where the road, the cars and the obstacles are in the playfield.
 *
 * The original has a table of heights and widths for each distance, in eight
 * steps through a segment. The road is a line from the bottom row to a
 * vanishing point, which moves sideways with each segment of a bend. The
 * same curve here has 64 steps through a segment and fractions of a pixel:
 * on flat road the row z segments ahead is 345.2 / (z + 3.48) - 3.2 rows
 * under the horizon, and the road is three pixels wide for each row and seven
 * more. The vanishing points are the original's table. */
#include <stdint.h>
#include <string.h>
#include <arch/zxn.h>

#include "game/game.h"
#include "game/view.h"

/* For heights(): the distance table's entry for segment 1, and what the slopes
 * add up to, 8192 for flat. */
static const uint16_t *high_at;
static int16_t high_sum;

/* proj_s, proj_w, proj_y and proj_clip from boundary 1 on. A slope of n lifts
 * or lowers what is after it by n / 64 of its height. */
static void heights(void) __naked __preserves_regs(iyl,iyh)
{
__asm
    push ix
    ld ixl,0                    ; offset in the arrays
    ld a,(_ring_at)
    ld ixh,a
    ld hl,128                   ; the lowest row so far
    ld (heights_low+1),hl
    ld hl,(_high_sum)
    exx
    ld hl,(_high_at)            ; hl2 = where the rows from the horizon are
    exx
heights_next:
    ; hl = the sum: add the slope of the segment before, times 128
    ex de,hl
    ld a,ixh
    ld hl,_ring_slope
    add hl,a
    inc a
    and a,31
    ld ixh,a
    ld a,(hl)
    or a,a
    jr z,heights_level
    ld h,a
    ld l,0
    sra h
    rr l
    add hl,de
    ex de,hl
heights_level:
    push de                     ; the sum
    exx
    ld e,(hl)
    inc hl
    ld d,(hl)
    add hl,127                  ; ZPARTS entries on
    push de
    exx
    pop bc                      ; bc = rows from the horizon, 8.8
    inc ixl
    inc ixl
    ld a,ixl
    ld hl,_proj_s
    add hl,a
    ld (hl),c
    inc hl
    ld (hl),b
    ; the width: three pixels a row and seven more, in 1/16
    ld h,b
    ld l,c
    srl h
    rr l
    add hl,bc                   ; one and a half, no more than 36864
    ld a,l
    srl h
    rra
    srl h
    rra
    srl h
    rra
    ld l,a
    ld a,ixl
    ld de,112
    add hl,de
    ex de,hl
    ld hl,_proj_w
    add hl,a
    ld (hl),e
    inc hl
    ld (hl),d
    ; the row: sum * rows / 65536 is in 1/32 rows
    pop hl
    push hl
    ld a,h
    cp a,0x20
    jr nz,heights_sloped
    ld a,l
    or a,a
    jr nz,heights_sloped
    ; flat: the rows from the horizon as they are
    ld a,c
    add a,a                     ; the carry is half a row
    ld a,b
    adc a,32                    ; ROAD_TOP
    ld e,a
    ld d,0
    jr heights_put
heights_sloped:
    ld a,h
    ld d,l
    ld e,b
    mul d,e
    push de
    ld d,a
    ld e,c
    mul d,e
    pop hl
    add hl,de
    ld l,h
    ld h,0
    rl h
    ld d,a
    ld e,b
    mul d,e
    add hl,de
    or a,a
    jp p,heights_plus
    or a,a
    sbc hl,bc
heights_plus:
    ; to rows: three bits up are the whole ones in h
    ld de,16
    add hl,de
    add hl,hl
    add hl,hl
    add hl,hl
    ld a,h
    ld l,a
    add a,a
    sbc a,a
    ld h,a
    ld de,32                    ; ROAD_TOP
    add hl,de
    ex de,hl
heights_put:
    ld a,ixl
    ld hl,_proj_y
    add hl,a
    ld (hl),e
    inc hl
    ld (hl),d
heights_low:
    ld hl,0
    or a,a
    sbc hl,de
    jp m,heights_same
    ld (heights_low+1),de
heights_same:
    ld de,(heights_low+1)
    ld hl,_proj_clip
    add hl,a
    ld (hl),e
    inc hl
    ld (hl),d
    pop hl                      ; the sum
    ld a,ixl
    cp a,42                     ; 2 * DEPTHS
    jp nz,heights_next
    pop ix
    ret
__endasm;
}

/*
static void heights(void)
{
    uint8_t d;
    int16_t low = ROAD_TOP + ROAD_ROWS;

    for (d = 1; d <= DEPTHS; ++d) {
        high_sum += ring_slope[(ring_at + d - 1) & RING_MASK] * 128;
        proj_s[d] = *high_at;
        proj_w[d] = (*high_at >> 4) * 3 + 112;
        proj_y[d] = ROAD_TOP + ((mulhi(high_sum, *high_at) + 16) >> 5);
        if (proj_y[d] < low)
            low = proj_y[d];
        proj_clip[d] = low;
        high_at += ZPARTS;
    }
}
*/

/* For bends(). */
static int16_t *bend_out;
static const uint16_t *bend_shrink;     /* for the first segment, */
static const uint16_t *bend_next;       /*   and for the one after it */
static int16_t bend_x;                  /* 1/16 pixel */
static int16_t bend_at;                 /* entry of the vanishing points, 8.8 */
static uint8_t bend_mirror;             /* 0 or 0xFF */

/* A road from bend_x at the bottom row: in each segment the edge goes straight
 * towards that segment's vanishing point. */
static void bends(void) __naked __preserves_regs(iyl,iyh)
{
__asm
    push ix
    ld a,(_bend_mirror)
    ld (bends_mirror+1),a
    ld (bends_mirror2+1),a
    ld a,(_bend_at)
    ld (bends_part+1),a
    ld a,(_bend_at+1)
    ld ixh,a                    ; ixh = entry of the vanishing points
    ld ixl,21                   ; DEPTHS
    ld a,(_ring_at)
    exx
    ld c,a                      ; c2 = entry of the ring
    ld de,(_bend_out)           ; de2 = where the edge goes
    inc de
    inc de
    exx
    ld hl,(_bend_x)             ; hl = the edge
bends_next:
    push hl
    exx
    ld a,c
    ld hl,_ring_curve
    add hl,a
    inc a
    and a,31
    ld c,a
    ld a,(hl)
    exx
    sra a                       ; the ring has twice the value
bends_mirror:
    xor a,0
bends_mirror2:
    sub a,0
    add a,ixh
    jp p,bends_low
    xor a,a
bends_low:
    cp a,95
    jr c,bends_high
    ld a,94
bends_high:
    ld ixh,a
    ; the vanishing point, between two of the table
    add a,a
    ld hl,0x4000                ; TA->bend
    add hl,a
    ld c,(hl)
    inc hl
    ld b,(hl)                   ; bc = the one before
    add hl,191                  ; from bend to bend_by
    ld e,(hl)
    inc hl
    ld h,(hl)                   ; h and e = the way to the next one
bends_part:
    ld a,0
    ld d,a
    mul d,e
    ld l,d
    ld d,h
    ld e,a
    mul d,e
    ld h,0
    add hl,de
    add hl,bc
    pop de
    push de
    or a,a
    sbc hl,de                   ; hl = the way to it
    ex de,hl
    ld hl,(_bend_shrink)
    ld c,(hl)
    inc hl
    ld b,(hl)                   ; bc = how much of it
    ld hl,(_bend_next)
    ld (_bend_shrink),hl
    add hl,128                  ; ZPARTS entries on
    ld (_bend_next),hl
    ; de * bc / 65536, de signed
    ex de,hl
    ld a,h
    ld d,l
    ld e,b
    mul d,e
    push de
    ld d,a
    ld e,c
    mul d,e
    pop hl
    add hl,de
    ld l,h
    ld h,0
    rl h
    ld d,a
    ld e,b
    mul d,e
    add hl,de
    or a,a
    jp p,bends_plus
    or a,a
    sbc hl,bc
bends_plus:
    pop de
    add hl,de
    push hl
    exx
    pop hl
    ex de,hl
    ld (hl),e
    inc hl
    ld (hl),d
    inc hl
    ex de,hl
    exx
    dec ixl
    jp nz,bends_next
    pop ix
    ret
__endasm;
}

/*
static void bends(void)
{
    uint8_t d, i, a = ring_at;
    int8_t k;

    for (d = 0; d < DEPTHS; ++d) {
        k = ring_curve[a] >> 1;
        a = (a + 1) & RING_MASK;
        bend_at += (bend_mirror ? -k : k) << 8;         // kept in the table
        i = bend_at >> 8;
        bend_x += mulhi(TA->bend[i] + ((TA->bend_by[i] * (uint8_t)bend_at) >> 8) - bend_x, *bend_shrink);
        bend_shrink = bend_next;
        bend_next += ZPARTS;
        *++bend_out = bend_x;
    }
}
*/

static void curve(int16_t *out, int16_t x, uint8_t mirrored)
{
    int8_t k = ring_curve[ring_at] >> 1;

    if (mirrored)
        k = -k;
    *out = x;
    bend_out = out;
    bend_x = x;
    bend_mirror = mirrored ? 0xFF : 0;
    bend_at = (32 << 8) - (int16_t)k * road_frac;
    bend_shrink = TA->shrink_near + (road_frac >> 2);
    bend_next = TA->shrink + (ZPARTS - (road_frac >> 2));
    bends();
}

/* How many eighths of the four lanes are closed on each side of a segment, at
 * its near end and at its far one. */
static uint8_t lane_left[2], lane_right[2];

/* A change of width takes two segments. The lane byte has the lanes at the end
 * of it. */
static uint8_t lanes_last;              /* what lane_left and lane_right are for */

static void lanes_edges(uint8_t lanes)
{
    uint8_t edge = lanes & LANE_EDGE, i, near_less, far_less;

    if (lanes == lanes_last)
        return;
    lanes_last = lanes;
    lane_left[0] = lane_left[1] = lane_right[0] = lane_right[1] = 0;
    if (!edge)
        return;
    if (lanes & LANE_SPECIAL) {
        if (!(lanes & LANE_THREE))
            lane_right[0] = lane_right[1] = 2;          /* tunnel */
        return;                                         /* dirt track, fork */
    }
    i = (uint8_t)(edge - 1) << 1;
    lane_left[0] = lane_left[1] = i;
    i = (lanes & LANE_THREE ? 2 : 4) - i;
    lane_right[0] = lane_right[1] = i;
    if (!(lanes & (LANE_HALF1 | LANE_HALF2)))
        return;
    /* What is closed is for the narrow end. The change takes two segments, an
     * eighth in each: how many eighths less are closed at the two edges of this
     * segment. */
    if (!(lanes & LANE_RIGHT) == !(lanes & LANE_TOWARDS)) {
        /* it closes ahead */
        near_less = lanes & LANE_HALF1 ? 2 : 1;
        far_less = near_less - 1;
    } else {
        /* it opens */
        near_less = lanes & LANE_HALF1 ? 0 : 1;
        far_less = near_less + 1;
    }
    if (lanes & LANE_RIGHT) {
        lane_right[0] -= near_less;
        lane_right[1] -= far_less;
    } else {
        lane_left[0] -= near_less;
        lane_left[1] -= far_less;
    }
}

static void edges_at(uint8_t d)
{
    int16_t x = proj_x[d], left;
    uint16_t w = (uint16_t)proj_w[d];
    uint8_t lanes = ring_lanes[(ring_at + d - 1) & RING_MASK], i;

    left = x - w + 8;
    x += 8;
    if (lanes) {
        w >>= 3;
        lanes_edges(lanes);
        for (i = lane_left[1]; i; --i)
            left += w;
        for (i = lane_right[1]; i; --i)
            x -= w;
    }
    proj_left[d] = left >> 4;
    proj_right[d] = x >> 4;
}

/* a + (b - a) * part / 256. */
static int16_t between(const int16_t *a, uint8_t part) __naked __preserves_regs(iyl,iyh) __z88dk_callee
{
    (void)a;
    (void)part;
__asm
    pop de
    pop hl
    dec sp
    pop bc                      ; b = part
    push de
    ld e,(hl)
    inc hl
    ld d,(hl)
    inc hl
    ld a,(hl)
    inc hl
    ld h,(hl)
    ld l,a
    push de                     ; a
    or a,a
    sbc hl,de                   ; hl = b - a
    ld c,h
    ld d,l
    ld e,b
    mul d,e
    ld l,d
    ld d,h
    ld e,b
    mul d,e
    ld h,0
    add hl,de                   ; as if b - a had no sign
    bit 7,c
    jr z,between_plus
    ld a,h
    sub a,b
    ld h,a
between_plus:
    pop de
    add hl,de
    ret
__endasm;
}

/*
static int16_t between(const int16_t *a, uint8_t part)
{
    return a[0] + (int16_t)(((int32_t)(a[1] - a[0]) * part) >> 8);
}
*/

/* Puts the cars and the obstacles in the view. */
static void place_cars(void)
{
    car_t *c;
    uint16_t near, z;
    int16_t x, w;
    uint8_t i, d, part;

    for (i = CARS, c = cars; i; --i, ++c) {
        c->seen = 0;
        if (!c->used || c->dist >= DEPTHS || !c->dist)
            continue;
        near = (uint16_t)c->part + road_frac;
        z = c->dist << 8;
        z = z <= near ? 0 : z - near;
        /* the boundary behind it, and how far it is towards the next one */
        z += road_frac;
        d = (uint8_t)(z >> 8);
        part = (uint8_t)z;
        if (d >= DEPTHS)
            continue;
        if (!d) {
            /* the near edge is where the segment has got to */
            part = part <= road_frac ? 0 : (uint8_t)(((uint16_t)(uint8_t)(part - road_frac) * (recip[(uint8_t)(255 - road_frac) >> 1 | 1] >> 8)) >> 1);
        }
        x = between(&proj_x[d], part);
        w = between(&proj_w[d], part);
        c->y = between(&proj_y[d], part);
        c->s = (uint16_t)between((const int16_t *)&proj_s[d], part);
        c->x = (x - w + mulhi(w, (uint16_t)c->across << 8) + 8) >> 4;
        c->seen = 1;
    }
}

/* The new edges of a road with closed lanes, at each boundary, 1/16 pixel, and
 * the ROW_* of each segment. */

static uint8_t run_lanes, run_kind;     /* the lanes of a run of segments */
static uint8_t run_left, run_right;     /* eighths closed on each side */
static uint8_t run_end;                 /* the run ends here at the latest */

/* The edges at the far end of segment d and of the ones after it that have the
 * same lanes. Returns the first segment that has others. */
static uint8_t closed_run(uint8_t d) __naked __z88dk_fastcall __preserves_regs(iyl,iyh)
{
    (void)d;
__asm
    ; c = the segment, b = the entry in the ring
    ld c,l
    ld a,(_ring_at)
    add a,l
    ld b,a
    ld a,(_run_left)
    or a,a
    jr nz,closed_run_next
    ld a,(_run_right)
    cp a,2
    jr z,closed_one
closed_run_next:
    ld a,c
    ld hl,_kinds
    add hl,a
    ld a,(_run_kind)
    ld (hl),a
    push bc
    ld a,c
    add a,a
    add a,2
    ld c,a                      ; c = twice the boundary
    ld hl,_proj_w
    add hl,a
    ld e,(hl)
    inc hl
    ld d,(hl)                   ; de = w
    ld hl,_proj_x
    add hl,a
    ld a,(hl)
    inc hl
    ld h,(hl)
    ld l,a                      ; hl = x
    push hl                     ; for the right edge
    or a,a
    sbc hl,de
    ex de,hl                    ; de = x - w
    srl h
    rr l
    srl h
    rr l
    srl h
    rr l                        ; hl = an eighth
    push hl
    push de
    ld a,(_run_left)
    call closed_times
    pop de
    add hl,de
    ex de,hl
    ld hl,_closed_left
    ld a,c
    add hl,a
    ld (hl),e
    inc hl
    ld (hl),d
    pop hl
    ld a,(_run_right)
    call closed_times
    ex de,hl
    pop hl
    or a,a
    sbc hl,de
    ex de,hl
    ld hl,_closed_right
    ld a,c
    add hl,a
    ld (hl),e
    inc hl
    ld (hl),d
    pop bc
    inc c
    inc b
    ld a,(_run_end)
    cp a,c
    jr z,closed_run_end
    ld a,b
    and a,31
    ld hl,_ring_lanes
    add hl,a
    ld a,(_run_lanes)
    cp a,(hl)
    jr z,closed_run_next
closed_run_end:
    ld l,c
    ret

    ; one lane of the four, on the right, as in a tunnel: a quarter of the width
closed_one:
    ld a,c
    ld hl,_kinds
    add hl,a
    ld a,(_run_kind)
    ld (hl),a
    push bc
    ld a,c
    add a,a
    add a,2
    ld hl,_proj_w
    add hl,a
    ld e,(hl)
    inc hl
    ld d,(hl)                   ; de = w
    ld hl,_proj_x
    add hl,a
    ld c,(hl)
    inc hl
    ld b,(hl)                   ; bc = x
    push de
    ld h,b
    ld l,c
    or a,a
    sbc hl,de
    ex de,hl
    ld hl,_closed_left
    add hl,a
    ld (hl),e
    inc hl
    ld (hl),d
    pop de
    srl d
    rr e
    srl d
    rr e
    ld h,b
    ld l,c
    or a,a
    sbc hl,de
    ex de,hl
    ld hl,_closed_right
    add hl,a
    ld (hl),e
    inc hl
    ld (hl),d
    pop bc
    inc c
    inc b
    ld a,(_run_end)
    cp a,c
    jr z,closed_run_end
    ld a,b
    and a,31
    ld hl,_ring_lanes
    add hl,a
    ld a,(_run_lanes)
    cp a,(hl)
    jr z,closed_one
    ld l,c
    ret

    ; hl = hl * a, for a to 8
closed_times:
    ld d,l
    ld e,a
    mul d,e
    ld l,a
    ld a,d
    ld d,h
    ld h,e
    ld e,l
    mul d,e
    add a,e
    ld l,h
    ld h,a
    ret
__endasm;
}

/*
static uint8_t closed_run(uint8_t d)
{
    uint16_t w;

    do {
        kinds[d] = run_kind;
        w = proj_w[++d] >> 3;
        closed_left[d] = proj_x[d] - proj_w[d] + w * run_left;
        closed_right[d] = proj_x[d] - w * run_right;
    } while (d != run_end && ring_lanes[(ring_at + d) & RING_MASK] == run_lanes);
    return d;
}
*/

/* The left edge and the middle of four lanes at each boundary, 1/16 pixel. For a
 * fork, also the inner edge of its right road: half of four lanes from the outer
 * one. */
static void lefts(void) __naked __preserves_regs(iyl,iyh)
{
__asm
    ld a,(_fork_seen)
    or a,a
    ld a,0x18                   ; JR, over the part for a fork
    jr z,lefts_set
    ld a,0x3E                   ; or LD A,n
lefts_set:
    ld (lefts_fork),a
    ld c,0
lefts_next:
    ld a,c
    ld hl,_proj_w
    add hl,a
    ld e,(hl)
    inc hl
    ld d,(hl)
    ld hl,_proj_x
    add hl,a
    ld a,(hl)
    inc hl
    ld h,(hl)
    ld l,a
    srl d
    rr e                        ; half of the width
    or a,a
    sbc hl,de
    push hl
    or a,a
    sbc hl,de
    ex de,hl
lefts_fork:
    jr lefts_put
    push de
    ld a,c
    ld hl,_proj_w
    add hl,a
    ld e,(hl)
    inc hl
    ld d,(hl)
    srl d
    rr e
    ld hl,_proj_x2
    add hl,a
    ld a,(hl)
    inc hl
    ld h,(hl)
    ld l,a
    or a,a
    sbc hl,de
    ex de,hl
    ld a,c
    ld hl,_gore_right
    add hl,a
    ld (hl),e
    inc hl
    ld (hl),d
    pop de
lefts_put:
    ld a,c
    ld hl,_road_left
    add hl,a
    ld (hl),e
    inc hl
    ld (hl),d
    pop de
    ld hl,_road_middle
    add hl,a
    ld (hl),e
    inc hl
    ld (hl),d
    inc c
    inc c
    ld a,c
    cp a,44                     ; 2 * (DEPTHS + 1)
    jr nz,lefts_next
    ret
__endasm;
}

/*
static void lefts(void)
{
    uint8_t d;

    for (d = 0; d <= DEPTHS; ++d) {
        road_middle[d] = proj_x[d] - (proj_w[d] >> 1);
        road_left[d] = proj_x[d] - proj_w[d];
        if (fork_seen)
            gore_right[d] = proj_x2[d] - (proj_w[d] >> 1);
    }
}
*/

void *closed_find(void)
{
    uint8_t d, lanes, any = 0, end, whole = fork_seen;
    const uint8_t *p = ring_lanes;
    uint16_t w;

    memset(kinds, ROW_WHOLE, DEPTHS);
    for (d = RING / 4; d; --d) {
        any |= *p++;
        any |= *p++;
        any |= *p++;
        any |= *p++;
    }
    if (!any) {
        lefts();
        return 0;                           /* all four lanes, all the way */
    }
    run_end = DEPTHS;
    if (fork_seen && fork_depth < DEPTHS) {
        run_end = fork_depth;
        memset(kinds + run_end, ROW_FORK, (uint8_t)(DEPTHS - run_end));
    }
    d = 0;
    end = run_end;
    if (tunnel_end && tunnel_end < end)
        run_end = tunnel_end;
    while (d < end) {
        if (d == run_end)
            run_end = end;                  /* beyond the end of a tunnel */
        lanes = ring_lanes[(ring_at + d) & RING_MASK];
        lanes_edges(lanes);
        run_kind = ROW_WHOLE;
        if (lane_right[0] | lane_right[1])
            run_kind |= ROW_RIGHT;
        if (lane_left[0] | lane_left[1])
            run_kind |= ROW_LEFT;
        if (tunnel_end && d >= tunnel_end)
            run_kind = ROW_WINDOW;
        if (run_kind == ROW_WHOLE) {
            whole = 1;
            do
                ++d;
            while (d < run_end && ring_lanes[(ring_at + d) & RING_MASK] == lanes);
            continue;
        }
        if (!d) {
            w = (ROAD_WIDTH << 4) >> 3;
            closed_left[0] = proj_x[0] - (ROAD_WIDTH << 4) + w * lane_left[0];
            closed_right[0] = proj_x[0] - w * lane_right[0];
        } else if (kinds[d - 1] == ROW_WHOLE) {
            closed_left[d] = proj_x[d] - proj_w[d];
            closed_right[d] = proj_x[d];
        }
        run_lanes = lanes;
        run_left = lane_left[1];
        run_right = lane_right[1];
        d = closed_run(d);
    }
    if (whole)                              /* or a fork */
        lefts();
    return 0;
}

void *project_run(void)
{
    int16_t gap;
    uint8_t d, i;

    ZXN_WRITE_MMU2(PAGE_TABLES);

    proj_s[0] = (ROAD_ROWS << 8) - 128;
    proj_y[0] = proj_clip[0] = ROAD_TOP + ROAD_ROWS;
    proj_w[0] = ROAD_WIDTH << 4;
    high_sum = 8192 - (int16_t)ring_slope[ring_at] * road_frac / 2;
    high_at = TA->height + (ZPARTS - (road_frac >> 2));
    heights();

    fork_seen = 0;
    i = ring_at;
    for (d = 0; d <= DEPTHS; ++d) {
        if ((ring_lanes[i] & LANE_FORK) == LANE_FORK) {
            fork_seen = 1;
            fork_depth = d;
            break;
        }
        i = (i + 1) & RING_MASK;
    }

    if (!fork_seen) {
        curve(proj_x, road_pos >> 1, 0);
    } else {
        gap = 0;
        if (fork_started)
            gap = ((fork_gap - 16) << 4) + (int16_t)((((uint16_t)fork_half << 8) | road_frac) >> 1);
        if (fork_right) {
            curve(proj_x2, road_pos >> 1, 1);
            curve(proj_x, (road_pos >> 1) - gap, 0);
        } else {
            curve(proj_x, road_pos >> 1, 0);
            curve(proj_x2, (road_pos >> 1) + gap, 1);
        }
        gap = 8 - (proj_w[1] >> 1);
        proj_gore_l = (proj_x[1] + gap) >> 4;
        proj_gore_r = (proj_x2[1] + gap) >> 4;
    }
    edges_at(1);
    if (fork_seen && !fork_depth)
        proj_right[1] = (proj_x2[1] + 8) >> 4;
    place_cars();
    return 0;
}

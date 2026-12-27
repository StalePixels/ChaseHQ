/* The road, the ground, the backdrop and the sky: every row of the playfield,
 * from the bottom up, as zxnDMA copies from the pictures of roadrows.c.
 *
 * A row is one copy when the road has all its lanes. A row with a closed lane
 * or a fork has more: each part is the same picture, moved so that its left or
 * right edge is where the road's edge is. A part that is not in the picture is
 * a row of plain ground. */
#include <stdint.h>
#include <string.h>
#include <arch/zxn.h>

#include "game/game.h"
#include "game/view.h"

/* An edge that moves in a straight line from row to row. */
typedef struct {
    fix_t at;
    fix_t by;
} edge_t;

/* What rows() draws. */
static edge_t edges[4];         /* closed lanes: road, new edges
                                   fork: left road, its inner edge, the inner
                                   edge of the right road, right road */
static uint16_t row_t, row_t_by;        /* 8.8, rows from the horizon */
static uint8_t row_n;
static uint8_t row_y;                   /* playfield row, one below the next */
static uint8_t row_band;                /* 0 or 2 */
static uint8_t row_kind;                /* ROW_* */
static uint8_t row_surface;             /* 0, or ROW_SURFACE for dirt */


/* The left and the right edge of the road that ROW_RIGHT and ROW_LEFT draw. */
static const int16_t *pair_a, *pair_b;
static uint8_t pair_seen;               /* seg_d of the last boundary where the
                                           middles were right, or 0xFF */

/* For put(). */
static uint16_t put_x;                  /* where the row has got to */
static uint8_t put_high;                /* high byte of the picture's row */
static uint8_t put_ground;
static uint8_t put_d;                   /* high byte of the row in Layer 2 */

/* The zxnDMA: memory to memory, two T-states each way, stop at the end. */
static void dma_ready(void) __naked __preserves_regs(d,e,iyl,iyh)
{
__asm
    ld hl,dma_ready_list
    ld bc,0x0E6B                ; 14 bytes to port 0x6B
    otir
    ret
dma_ready_list:
    defb 0xC3                   ; reset
    defb 0x65,0x00,0x01         ; from A to B, 256 bytes
    defb 0x54,0x02              ; A is memory and counts up
    defb 0x50,0x02              ; so is B
    defb 0xAD,0x00,0x00         ; continuous, B from 0x0000
    defb 0x82                   ; stop at the end
    defb 0x83,0x83
__endasm;
}

/* Copies part of a row: from put_x to `end`, off being the column of the
 * picture at x 0. */
static void put(void) __naked __preserves_regs(iyl,iyh)
{
__asm
    ; in: hl = end, de = off
    bit 7,h
    ret nz
    ld a,h
    or a,a
    jr z,put_end
    ld hl,0x0100
put_end:
    ld bc,(_put_x)
    push hl
    or a,a
    sbc hl,bc                   ; hl = length
    jr c,put_none
    jr z,put_none
    pop af                      ; af = end
    push af
    ex (sp),hl
    ld (_put_x),hl
    pop hl
    ex de,hl
    add hl,bc                   ; hl = column, de = length, bc = x
    ld a,h
    or a,a
    jp m,put_before
    cp a,2
    jr nc,put_plain             ; all of it is after the picture
    push hl
    add hl,de
    ld a,h
    cp a,2
    jr c,put_inside
    ld a,l
    or a,a
    jr nz,put_after
    ld a,h
    cp a,2
    jr z,put_inside
put_after:
    ; hl - 512 of the pixels are after the end of the picture
    ld a,l
    ld l,e
    ld h,d
    ld e,a
    ld d,0
    or a,a
    sbc hl,de                   ; hl = pixels inside, de = after
    ex (sp),hl
    push de
    exx
    pop de
    exx
    pop de                      ; hl = column, de = inside
    push de
    push bc
    call put_copy_road
    pop hl
    pop de
    add hl,de
    ld c,l
    ld b,h
    exx
    push de
    exx
    pop de
    jr put_plain
put_inside:
    pop hl
    jp put_copy_road
put_none:
    pop hl
    ret

put_before:
    ; -hl of the pixels are before the start of the picture
    push de
    ex de,hl
    ld hl,0
    or a,a
    sbc hl,de                   ; hl = before
    pop de
    or a,a
    push hl
    sbc hl,de
    pop hl
    jr nc,put_plain             ; all of it
    push hl
    push de
    push bc
    ex de,hl
    call put_plain
    pop hl
    pop de
    pop bc                      ; hl = x, de = length, bc = before
    add hl,bc
    push hl
    ex de,hl
    or a,a
    sbc hl,bc
    ex de,hl                    ; de = the rest
    pop bc
    ld hl,0
    jr put_copy_road

put_plain:
    ; de pixels of ground at x bc
    ld h,b
    ld l,c
    ld a,(_put_ground)
    ld h,a
    jr put_copy

put_copy_road:
    ld a,(_put_high)
    add a,h
    ld h,a
put_copy:
    ; hl = from, de = length, c = x
    ld a,0x7D
    out (0x6B),a
    ld a,l
    out (0x6B),a
    ld a,h
    out (0x6B),a
    ld a,e
    out (0x6B),a
    ld a,d
    out (0x6B),a
    ld a,0xAD
    out (0x6B),a
    ld a,c
    out (0x6B),a
    ld a,(_put_d)
    out (0x6B),a
    ld a,0xCF
    out (0x6B),a
    ld a,0x87
    out (0x6B),a
    ret
__endasm;
}

/* Draws row_n rows upwards, and moves the edges with them. */
static void rows(void) __naked __preserves_regs(iyl,iyh)
{
__asm
    ld a,(_row_kind)
    or a,a
    jp nz,rows_next

    ; Whole rows, with everything in registers and in the code itself.
    ; hl2 = row of the picture, de2 = its step, b2 = rows, c2 = row of Layer 2;
    ; hl and ixl = middle of the road and its fraction, de and ixh = its step
    push ix
    call rows_whole_ready
    ld a,(_row_table+1)
    ld (whole_table+1),a
    ld a,(_row_surface)
    ld (whole_surface+1),a
    ld a,(_row_band)
    ld (whole_band+1),a
    exx
    ld hl,(_row_t)
    ld de,(_row_t_by)
    ld a,(_row_n)
    ld b,a
    ld a,(_row_y)
    ld c,a
    exx
    ld a,(_edges)
    ld ixl,a
    ld a,(_edges+3)
    ld ixh,a
    ld hl,(_edges+1)
    ld de,(_edges+4)
whole_next:
    ld a,ixl
    add a,ixh
    ld ixl,a
    adc hl,de
    exx
    or a,a
    sbc hl,de
    ld a,h
    dec c
    exx
whole_surface:
    add a,0
    ld c,a
whole_table:
    ld b,0
    ld a,(bc)
    nextreg 0x52,a
    inc b
    ld a,(bc)
whole_band:
    add a,0
    ld (whole_high+1),a
    push hl
    xor a,a
    sub a,l
    ld l,a
    ld a,1
    sbc a,h                     ; a and l = the column at x 0
    jr z,whole_in
    ld h,a
    dec a
    or a,l
    jr nz,whole_cut
    ld a,1
whole_in:
    ld h,a
    ld a,0x1D
    out (0x6B),a
    ld a,l
    out (0x6B),a
whole_high:
    ld a,0
    add a,h
    out (0x6B),a
    ld a,0xA9
    out (0x6B),a
    exx
    ld a,c
    exx
    cp a,63
    jr z,whole_half
whole_row:
    and a,63
    out (0x6B),a
    ld a,0xCF
    out (0x6B),a
    ld a,0x87
    out (0x6B),a
    pop hl
    exx
    dec b
    exx
    jr nz,whole_next
    pop ix
    ret
whole_half:
    ld bc,0x123B
    ld a,0x4B                   ; L2_UPPER
    out (c),a
    ld a,63
    jr whole_row

whole_cut:
    ; some of the row is plain ground: h and l are the column
    push de
    ex de,hl
    ld a,(whole_high+1)
    ld (_put_high),a
    exx
    ld a,h
    push bc
    push de
    push hl
    exx
    ld a,(_row_band)
    rrca
    add a,0x60                  ; WIN_B
    ld (_put_ground),a
    exx
    ld a,c
    exx
    cp a,63
    jr nz,whole_cut_half
    ld bc,0x123B
    ld a,0x4B
    out (c),a
    ld a,63
whole_cut_half:
    and a,63
    ld (_put_d),a
    ld hl,0
    ld (_put_x),hl
    inc h
    call _put
    call rows_whole_ready
    exx
    pop hl
    pop de
    pop bc
    exx
    pop de
    pop hl
    exx
    dec b
    exx
    jp nz,whole_next
    pop ix
    ret

rows_next:
    ld a,(_row_kind)
    cp a,5
    jp z,roads_ready
    cp a,7
    jr z,two_joined
    cp a,3
    jp nc,parts_ready

    ; Two parts: a road with a lane closed on one side. The state of the edges
    ; and what is the same in all the rows are in the code itself.
    ; hl2 = row of the picture, de2 = its step, b2 = rows, c2 = row of Layer 2
    ; The road is in its place by the edge that shows: `ld a,c` and 0 for the left
    ; one, `ld a,b` and 1 for the right one
    ld hl,two_right
    ld bc,0x0079
    dec a
    jr z,two_ready
    ld hl,two_left
    ld bc,0x0178
    jr two_ready
two_joined:
    ld hl,two_middle
    ld bc,0x0079
two_ready:
    ld a,c
    ld (two_edge),a
    ld a,b
    ld (two_edge_high+1),a
    push ix
    ld (two_kind+1),hl
    ld a,(_row_table+1)
    ld (two_table+1),a
    ld a,(_row_band)
    ld (two_band+1),a
    ld a,(_edges)
    ld (two_part0+1),a
    ld a,(_edges+3)
    ld (two_by0+1),a
    ld hl,(_edges+1)
    ld (two_at0+1),hl
    ld hl,(_edges+4)
    ld (two_step0+1),hl
    ld a,(_edges+6)
    ld (two_part1+1),a
    ld a,(_edges+9)
    ld (two_by1+1),a
    ld hl,(_edges+7)
    ld (two_at1+1),hl
    ld hl,(_edges+10)
    ld (two_step1+1),hl
    exx
    ld hl,(_row_t)
    ld de,(_row_t_by)
    ld a,(_row_n)
    ld b,a
    ld a,(_row_y)
    ld c,a
    exx
two_next:
    exx
    dec c
    ld a,c
    cp a,63
    jr z,two_half
two_row:
    and a,63
    ld (two_d1+1),a
    ld (two_d2+1),a
    or a,a
    sbc hl,de
    ld a,h
    exx
    ld l,a
two_table:
    ld h,0
    ld a,(hl)
    nextreg 0x52,a
    inc h
    ld a,(hl)
two_band:
    add a,0
    ld (two_high1+1),a
    ld (two_high2+1),a
    inc h
    ld c,(hl)                   ; c = column of the left edge
    inc h
    ld b,(hl)                   ; b = column of the right edge, less 256
    inc h
    ld a,(hl)                   ; the width of the edge line
    ld ixl,a
two_part0:
    ld a,0
two_by0:
    add a,0
    ld (two_part0+1),a
two_at0:
    ld hl,0
two_step0:
    ld de,0
    adc hl,de
    ld (two_at0+1),hl
    ; hl = the column at x 0 of the road
two_edge:
    ld a,b
    sub a,l
    ld l,a
two_edge_high:
    ld a,1
    sbc a,h
    ld h,a
    push hl
two_part1:
    ld a,0
two_by1:
    add a,0
    ld (two_part1+1),a
two_at1:
    ld hl,0
two_step1:
    ld de,0
    adc hl,de
    ld (two_at1+1),hl
two_kind:
    jp two_right

two_half:
    exx
    ld bc,0x123B
    ld a,0x4B                   ; L2_UPPER
    out (c),a
    exx
    ld a,63
    jr two_row

two_right:
    ; the road, then from hl less the line the new edge
    ld a,b
    sub a,l
    ld c,a
    ld a,1
    sbc a,h
    ld b,a                      ; bc = the column at x 0 of the edge
    ld a,ixl
    ld e,a
    ld a,l
    sub a,e
    ld l,a
    jr nc,two_right_from
    dec h
two_right_from:
    pop de
    jr two_draw
two_middle:
    ; the left road by its left edge, then the right one by its right edge
    ld a,b
    sub a,l
    ld c,a
    ld a,1
    sbc a,h
    ld b,a
    ld de,(two_at0+1)
    add hl,de
    sra h
    rr l
    pop de
    jr two_draw
two_left:
    ; the new edge with its line, then the road
    ld a,c
    sub a,l
    ld e,a
    ld a,0
    sbc a,h
    ld d,a                      ; de = the column at x 0 of the edge
    ld a,ixl
    add hl,a
    pop bc
two_draw:
    ; from column de, and from x hl on from column bc + hl
    ld a,h
    or a,a
    jp nz,two_one
    ; both are in view
    ld a,d
    or a,a
    jp m,two_slow               ; ground from before the picture
    ld a,b
    or a,a
    jr z,two_both
    jp m,two_before
    dec a
    or a,c
    jp nz,two_slow              ; or from after it
    jr two_both
two_before:
    push hl
    add hl,bc
    bit 7,h
    pop hl
    jp nz,two_slow
two_both:
    ld a,l
    or a,a
    jp z,two_second
    ld a,0x7D
    out (0x6B),a
    ld a,e
    out (0x6B),a
    ld a,d
two_high1:
    add a,0
    out (0x6B),a
    ld a,l
    out (0x6B),a
    xor a,a
    out (0x6B),a
    ld a,0xAD
    out (0x6B),a
    xor a,a
    out (0x6B),a
two_d1:
    ld a,0
    out (0x6B),a
    ld a,0xCF
    out (0x6B),a
    ld a,0x87
    out (0x6B),a
    ; and the rest: the length is under 256 again, and the row the same
    ld e,l
    add hl,bc
    ld a,0x3D
    out (0x6B),a
    ld a,l
    out (0x6B),a
    ld a,(two_high1+1)
    add a,h
    out (0x6B),a
    xor a,a
    sub a,e
    out (0x6B),a
    ld a,0xA5
    out (0x6B),a
    ld a,e
    out (0x6B),a
    ld a,0xCF
    out (0x6B),a
    ld a,0x87
    out (0x6B),a
    jp two_end
two_second:
    ld e,l
    add hl,bc
    ld a,0x7D
    out (0x6B),a
    ld a,l
    out (0x6B),a
    ld a,h
two_high2:
    add a,0
    out (0x6B),a
    xor a,a
    sub a,e
    out (0x6B),a
    ld a,0
    jr nz,two_length
    inc a
two_length:
    out (0x6B),a
    ld a,0xAD
    out (0x6B),a
    ld a,e
    out (0x6B),a
two_d2:
    ld a,0
    out (0x6B),a
    ld a,0xCF
    out (0x6B),a
    ld a,0x87
    out (0x6B),a
two_end:
    exx
    dec b
    exx
    jp nz,two_next
    pop ix
    ret

two_one:
    ; only one of them is in view: the first when hl is over 255
    jp m,two_one_second
    ld b,d
    ld c,e
two_one_second:
    ld hl,0
    ld a,b
    or a,a
    jp z,two_second
    dec a
    or a,c
    jp z,two_second
two_slow:
    push bc
    push hl
    ld a,(two_high1+1)
    ld (_put_high),a
    ld a,(two_d1+1)
    ld (_put_d),a
    exx
    ld a,h
    push bc
    push de
    push hl
    exx
    call rows_ground
    exx
    pop hl
    pop de
    pop bc
    exx
    ld hl,0
    ld (_put_x),hl
    pop hl
    exx
    push bc
    push de
    push hl
    exx
    call _put
    exx
    pop hl
    pop de
    pop bc
    exx
    pop de
    exx
    push bc
    push de
    push hl
    exx
    ld hl,256
    call _put
    exx
    pop hl
    pop de
    pop bc
    exx
    jp two_end

    ; The same for a segment that keeps the usual case at both of its ends: the two
    ; copies are inside the picture, and start in its first half. So a column is a
    ; byte, and an edge needs 8.8 only. When only one of the two is in view, the
    ; code of the second copy is jumped over.
    ; ix = row of the picture, bc = its step, hl = the edge that the first column
    ; comes from, de = its step; hl2 = the other edge, bc2 = where the tables are,
    ; d2 = high byte of the picture, e2 = length; iyl = row, iyh = scratch
pair_draw:
    ; the edge that the road is placed by, then the new one
    ld hl,(_pair_a)
    ld a,(_row_kind)
    dec a
    jr z,pair_draw_first
    ld hl,(_pair_b)
pair_draw_first:
    ld de,_edges
    call edge_short
    ld hl,(_pair_b)
    ld a,(_row_kind)
    dec a
    jr z,pair_draw_second
    ld hl,(_pair_a)
pair_draw_second:
    ld de,_edges+6
    call edge_short
    call pair_ready
    jp _segments
pair_ready:
    push ix
    push iy
    ld a,(_row_table+1)
    ld (pair_r_table+1),a
    ld (pair_l_table+1),a
    ld a,(_row_band)
    ld (pair_r_band+1),a
    ld (pair_l_band+1),a
    ; rows in the lower half, then those in the upper one
    ld a,(_row_y)
    ld c,a                      ; c = the row under the first one
    ld a,(_row_n)
    ld b,a
    ld a,c
    sub a,b
    ld b,a                      ; b = the last one
    ld ix,(_row_t)
    ld a,c
    cp a,65
    jr c,pair_upper
    ld a,b
    cp a,64
    jr nc,pair_lower_all
    ld a,64
pair_lower_all:
    push bc
    call pair_rows
    pop bc
    ld a,b
    cp a,64
    jr nc,pair_end
    ld c,64
    push bc
    ld bc,0x123B
    ld a,0x4B                   ; L2_UPPER
    out (c),a
    pop bc
    jr pair_go
pair_upper:
    push bc
    ld bc,0x123B
    ld a,0x4B
    out (c),a
    pop bc
pair_go:
    ld a,b
    call pair_rows
pair_end:
    pop iy
    pop ix
    ret

    ; the rows from c - 1 to a, both in one half
pair_rows:
    and a,63
    ld (pair_r_last+1),a
    ld (pair_l_last+1),a
    ld a,c
    dec a
    and a,63
    inc a
    ld iyl,a
    ld a,(_row_kind)
    dec a
    jp nz,pair_left
    call pair_set
pair_r_next:
    add ix,bc
    add hl,de
    ld a,ixh
    exx
pair_r_by:
    ld de,0
    add hl,de
    ld c,a
pair_r_table:
    ld b,0
    ld a,(bc)
    nextreg 0x52,a
    inc b
    ld a,(bc)
pair_r_band:
    add a,0
    ld d,a
    inc b
    ld a,0x7D
    out (0x6B),a
    ld a,(bc)                   ; the column of the left edge
    exx
    sub a,h
    exx
    out (0x6B),a
    ld a,d
    out (0x6B),a
    inc b
    inc b
    ld a,(bc)                   ; the width of the edge line
    ld e,a
pair_r_length:
    ld a,h
    sub a,e
    ld iyh,a
    out (0x6B),a
pair_r_high:
    ld a,0
    out (0x6B),a
    ld a,0xAD
    out (0x6B),a
    xor a,a
    out (0x6B),a
    dec iyl
    ld a,iyl
    out (0x6B),a
    ld a,0xCF
    out (0x6B),a
    ld a,0x87
    out (0x6B),a
pair_r_only:
    jr pair_r_second
pair_r_second:
    ; from the edge on: its line starts where the length ends
    ld a,0x3D
    out (0x6B),a
    dec b
    ld a,(bc)                   ; the column of the right edge, less 256
    sub a,e
    out (0x6B),a
    ld a,d
    ccf
    adc a,0
    out (0x6B),a
    xor a,a
    sub a,iyh
    out (0x6B),a
    ld a,0xA5
    out (0x6B),a
    ld a,iyh
    out (0x6B),a
    ld a,0xCF
    out (0x6B),a
    ld a,0x87
    out (0x6B),a
pair_r_end:
    exx
    ld a,iyl
pair_r_last:
    cp a,0
    jp nz,pair_r_next
    jp pair_keep

pair_r_out:
    ; is the edge in view in the next row? hl2 is its place less 256
    ld de,(pair_r_by+1)
    bit 7,d
    jr z,pair_r_end             ; it does not move to the left
    push hl
    add hl,de
    pop hl
    jr c,pair_r_end
    push hl
    call pair_r_both
    pop hl
    jr pair_r_end

pair_r_both:
    ld hl,0x0018                ; JR to the next instruction
    ld (pair_r_only),hl
    xor a,a
    ld (pair_r_high+1),a
    ld a,0x7C                   ; LD A,H
    ld (pair_r_length),a
    ld a,0x93                   ; SUB A,E
    ld (pair_r_length+1),a
    ret

pair_left:
    call pair_set
pair_l_next:
    add ix,bc
    add hl,de
    ld a,ixh
    exx
pair_l_by:
    ld de,0
    add hl,de
    ld c,a
pair_l_table:
    ld b,0
    ld a,(bc)
    nextreg 0x52,a
    inc b
    ld a,(bc)
pair_l_band:
    add a,0
    ld d,a
    inc b
    ld a,0x7D
    out (0x6B),a
pair_l_only:
    jr pair_l_first
pair_l_first:
    ld a,(bc)                   ; the column of the left edge
    sub a,h
    out (0x6B),a
    ld a,d
    out (0x6B),a
    inc b
    inc b
    ld a,(bc)
    add a,h
    ld e,a                      ; the length, with the edge line
    out (0x6B),a
    xor a,a
    out (0x6B),a
    ld a,0xAD
    out (0x6B),a
    xor a,a
    out (0x6B),a
    dec iyl
    ld a,iyl
    out (0x6B),a
    ld a,0xCF
    out (0x6B),a
    ld a,0x87
    out (0x6B),a
    ld a,0x3D
    out (0x6B),a
    dec b
    ld a,(bc)                   ; the column of the right edge
    exx
    sub a,h
    exx
    add a,e
    out (0x6B),a
    ld a,d
    adc a,0
    out (0x6B),a
    xor a,a
    sub a,e
    out (0x6B),a
    ld a,0xA5
    out (0x6B),a
    ld a,e
pair_l_rest:
    out (0x6B),a
    ld a,0xCF
    out (0x6B),a
    ld a,0x87
    out (0x6B),a
    exx
    ld a,iyl
pair_l_last:
    cp a,0
    jp nz,pair_l_next
    jp pair_keep
pair_l_whole:
    ; the road from x 0 on, by its right edge
    inc b
    ld a,(bc)
    exx
    sub a,h
    exx
    out (0x6B),a
    ld a,d
    out (0x6B),a
    xor a,a
    out (0x6B),a
    inc a
    out (0x6B),a
    ld a,0xAD
    out (0x6B),a
    xor a,a
    out (0x6B),a
    dec iyl
    ld a,iyl
    jr pair_l_rest

    ; the registers, from edges[]: the first edge is the one that the road is
    ; placed by
pair_set:
    exx
    ld hl,(_edges+6)
    ld de,(_edges+9)
    exx
    ld hl,(_edges+9)
    ld (pair_r_by+1),hl
    ld (pair_l_by+1),hl
    ld hl,(_row_t_by)
    xor a,a
    sub a,l
    ld c,a
    sbc a,a
    sub a,h
    ld b,a
    ld hl,(_edges)
    ld de,(_edges+3)
    ret
    ; and back, for the other half
pair_keep:
    ld (_edges),hl
    exx
    ld (_edges+6),hl
    exx
    ret

    ; Carry when pair_ready can draw the segment. The middle of the road by each of
    ; its edges is from 2 to 242 at both ends, and so is the new edge, or it is out
    ; of view at both.
pair_look:
    ld a,(_seg_all)
    dec a
    or a,a                      ; no carry
    ret z                       ; one row in the lower half: the long way
    ld a,(_row_kind)
    dec a
    ld hl,(_pair_b)
    jr z,pair_look_edge
    ld hl,(_pair_a)
pair_look_edge:
    ld a,(_seg_d)
    add hl,a
    call pair_middles
    ret nc
    push hl
    ld e,(hl)
    inc hl
    ld d,(hl)                   ; de = the new edge at the far end
    dec hl
    dec hl
    ld a,(hl)
    dec hl
    ld l,(hl)
    ld h,a                      ; hl = at the near one
    ld a,(_row_kind)
    dec a
    jr nz,pair_look_left
    ld a,h
    dec a
    cp a,15                     ; 16 to 255
    jr nc,pair_look_right_out
    ld a,d
    dec a
    cp a,15
    jr nc,pair_look_no
    call pair_r_both
    pop hl
    scf
    ret
pair_look_right_out:
    ; 256 to 511 at the near end: 256 pixels of the road, until the edge comes in
    ; view. It must not go to the right on its way.
    ld a,h
    sub a,16
    cp a,16
    jr nc,pair_look_no
    push hl
    or a,a
    sbc hl,de
    pop hl
    jp m,pair_look_no
    ld a,d
    dec a
    cp a,31
    jr nc,pair_look_no
    ld a,0x18
    ld (pair_r_only),a
    ld a,pair_r_out-pair_r_second
    ld (pair_r_only+1),a
    ld a,1
    ld (pair_r_high+1),a
    ld a,0xAF                   ; XOR A,A
    ld (pair_r_length),a
    xor a,a                     ; NOP
    ld (pair_r_length+1),a
    pop hl
    scf
    ret
pair_look_left:
    ld a,h
    cp a,15                     ; 0 to 239
    jr nc,pair_look_left_out
    ld a,d
    cp a,15
    jr nc,pair_look_no
    ld hl,0x0018
    ld (pair_l_only),hl
    pop hl
    scf
    ret
pair_look_left_out:
    ; -16 and less
    ld a,h
    inc a
    jp p,pair_look_no
    ld a,d
    inc a
    jp p,pair_look_no
    ld a,0x18
    ld (pair_l_only),a
    ld a,pair_l_whole-pair_l_first
    ld (pair_l_only+1),a
    pop hl
    scf
    ret
pair_look_no:
    pop hl
    or a,a
    ret

    ; carry when the four middles are in that range; keeps hl
pair_middles:
    push hl
    ld a,(_seg_d)
    sub a,2
    ld b,a
    ld a,(_pair_seen)
    cp a,b
    jr z,pair_middles_far
    ld a,b
    call pair_middle
    jr nc,pair_middles_end
pair_middles_far:
    ld a,(_seg_d)
    call pair_middle
    jr nc,pair_middles_end
    ld a,c
    ld (_pair_seen),a
    scf
pair_middles_end:
    pop hl
    ret
pair_middle:
    ld c,a                      ; c stays
    ld hl,_proj_w
    add hl,a
    ld e,(hl)
    inc hl
    ld d,(hl)
    srl d
    rr e                        ; de = half of the road
    ld hl,(_pair_a)
    add hl,a
    ld a,(hl)
    inc hl
    ld h,(hl)
    ld l,a
    add hl,de
    add hl,-32
    ld a,h
    cp a,15
    ret nc
    ld a,c
    ld hl,(_pair_b)
    add hl,a
    ld a,(hl)
    inc hl
    ld h,(hl)
    ld l,a
    or a,a
    sbc hl,de
    add hl,-32
    ld a,(_row_kind)
    dec a
    ld a,h
    jr z,pair_middle_right
    cp a,15
    ret
pair_middle_right:
    ; the second copy starts at a place of its own: any middle from 2 on
    add a,a
    ccf
    ret

    ; An edge as pair_ready has it: 8.8 at (de), its step at (de + 3). hl = its
    ; places at the boundaries. The segment has two rows or more.
edge_short:
    push de
    ld a,(_seg_d)
    add hl,a
    ld e,(hl)
    inc hl
    ld d,(hl)
    dec hl
    dec hl
    ld a,(hl)
    dec hl
    ld l,(hl)
    ld h,a
    ex de,hl
edge_short_ends:
    ; hl = the far end, de = the near one, the address for the result on the stack
    push de
    or a,a
    sbc hl,de
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld bc,(_set_recip)
    bit 7,h
    jr nz,edge_short_minus
    call edge_times
    ex de,hl
    jr edge_short_from
edge_short_minus:
    xor a,a
    sub a,l
    ld l,a
    sbc a,a
    sub a,h
    ld h,a
    call edge_times
    xor a,a
    sub a,l
    ld e,a
    sbc a,a
    sub a,h
    ld d,a
edge_short_from:
    ; de = the step; from half a step before the first row
    pop hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,128
    push de
    sra d
    rr e
    or a,a
    sbc hl,de
    pop de
    ld a,(_set_skip)
    or a,a
    jr z,edge_short_put
edge_short_skip:
    add hl,de
    dec a
    jr nz,edge_short_skip
edge_short_put:
    pop bc
    ld a,l
    ld (bc),a
    inc bc
    ld a,h
    ld (bc),a
    inc bc
    inc bc
    ld a,e
    ld (bc),a
    inc bc
    ld a,d
    ld (bc),a
    ret

    ; The two roads of a fork, when roads_fit is true at both ends: the middle
    ; between them is the length of the first copy, and half of the gap, g, is what
    ; moves the pictures. So the first one starts at its right edge + g - length,
    ; and the second one at its left edge - g. Returns no carry, and draws nothing,
    ; when the gap is over 254 pixels or the middle rounds to 256, a length of 0.
twin_draw:
    ld a,(_seg_d)
    call twin_ends
    ret nc
    push hl                     ; the middle and half of the gap at the far end
    push de
    ld a,(_seg_d)
    sub a,2
    call twin_ends
    jp nc,twin_no
    pop bc
    ex (sp),hl                  ; hl = far middle, the near one on the stack
    push bc
    push de
    ; edge_short_ends pops the address: the middle first
    ld de,twin_middle
    push de
    ld de,_edges
    push de
    ld b,h
    ld c,l
    ld hl,8
    add hl,sp
    ld e,(hl)
    inc hl
    ld d,(hl)
    ld h,b
    ld l,c
    jp edge_short_ends
twin_middle:
    pop de                      ; half of the gap: near, far
    pop hl
    ld bc,twin_gap
    push bc
    ld bc,_edges+6
    push bc
    jp edge_short_ends
twin_gap:
    pop hl                      ; the near middle
    ld hl,twin_rows
twin_go:
    ld (twin_any+1),hl
    push ix
    push iy
    ld a,(_row_table+1)
    ld (twin_table+1),a
    ld (lone_table+1),a
    ld a,(_row_band)
    or a,a
    jp z,twin_dark
    ld a,13                     ; FORK_BAND
twin_dark:
    ld (twin_band+1),a
    ld (lone_band+1),a
    ld a,(_row_y)
    ld c,a
    ld a,(_row_n)
    ld b,a
    ld a,c
    sub a,b
    ld b,a
    ld ix,(_row_t)
    ld a,c
    cp a,65
    jp c,twin_upper
    ld a,b
    cp a,64
    jp nc,twin_lower_all
    ld a,64
twin_lower_all:
    push bc
    call twin_any
    pop bc
    ld a,b
    cp a,64
    jp nc,twin_end
    ld c,64
twin_upper:
    push bc
    ld bc,0x123B
    ld a,0x4B                   ; L2_UPPER
    out (c),a
    pop bc
    ld a,b
    call twin_any
twin_end:
    pop iy
    pop ix
    scf
    ret
twin_any:
    jp twin_rows
twin_no:
    pop de
    pop hl
    or a,a
    ret

    ; at boundary a / 2: hl = the middle between the roads, de = half of the gap;
    ; no carry when the gap is too wide, or the middle is 255.5 pixels or more
twin_ends:
    ld c,a
    ld hl,_road_middle
    add hl,a
    ld e,(hl)
    inc hl
    ld d,(hl)
    ld a,c
    ld hl,_gore_right
    add hl,a
    ld a,(hl)
    inc hl
    ld h,(hl)
    ld l,a
    push hl
    add hl,de
    sra h
    rr l
    ex (sp),hl
    or a,a
    sbc hl,de
    sra h
    rr l
    ex de,hl
    pop hl
    ld a,d
    add a,7                     ; -112 to 111 pixels
    cp a,14
    ret nc
    push hl
    add hl,8
    ld a,h
    cp a,16
    pop hl
    ret

    ; One road of the two, when the other one is out of view, or as good as that,
    ; at both ends: one copy of its own picture, with the middle of the road at
    ; column 128. Returns no carry, and draws nothing, in all other cases.
lone_draw:
    ld a,(_seg_d)
    call twin_ends
    push hl
    ld a,(_seg_d)
    sub a,2
    call twin_ends
    pop de                      ; hl and de = half way between the roads
    ld a,h
    or a,a
    jp m,lone_right
    cp a,15                     ; 240 pixels
    jp nc,lone_left
    or a,a
    jp nz,lone_no
    bit 7,l                     ; 8 pixels
    jp nz,lone_no
lone_right:
    ld a,d
    or a,a
    jp m,lone_right_too
    jp nz,lone_no
    bit 7,e
    jp nz,lone_no
lone_right_too:
    ld de,_proj_x2              ; its middle is a quarter of the width from here
    ld a,0xFF
    jp lone_ends
lone_left:
    ld a,d
    or a,a
    jp m,lone_no
    cp a,15
    jp c,lone_no
    ld de,_road_left
    xor a,a
lone_ends:
    ld (lone_way+1),a
    ld a,(_seg_d)
    call lone_middle
    ret nc
    push hl
    ld a,(_seg_d)
    sub a,2
    call lone_middle
    pop de                      ; hl = near, de = far
    ret nc
    ld a,(_seg_all)
    dec a
    jp z,lone_one
    ex de,hl
    ld bc,lone_go
    push bc
    ld bc,_edges
    push bc
    jp edge_short_ends
lone_one:
    ; one row: half way, and no step
    add hl,de
    add hl,hl
    add hl,hl
    add hl,hl
    ld (_edges),hl
    ld hl,0
    ld (_edges+3),hl
    ld (_row_t_by),hl
lone_go:
    ld hl,lone_rows
    jp twin_go
lone_no:
    or a,a
    ret

    ; hl = the middle of the road at boundary a / 2; carry when it is from 2 to 254.
    ; de stays
lone_middle:
    ld c,a
    ld h,d
    ld l,e
    add hl,a
    ld a,(hl)
    inc hl
    ld h,(hl)
    ld l,a
    push de
    push hl
    ld a,c
    ld hl,_proj_w
    add hl,a
    ld e,(hl)
    inc hl
    ld d,(hl)
    srl d
    rr e
    srl d
    rr e
    pop hl
lone_way:
    ld a,0
    or a,a
    jp z,lone_add
    sbc hl,de
    jp lone_look
lone_add:
    add hl,de
lone_look:
    pop de
    ld bc,-32
    push hl
    add hl,bc
    ld a,h
    pop hl
    cp a,15
    ret

lone_rows:
    and a,63
    ld (lone_last+1),a
    ld a,c
    dec a
    and a,63
    inc a
    ld iyl,a
    call pair_set
    call rows_whole_ready
lone_next:
    add ix,bc
    add hl,de
    ld a,ixh
    exx
    srl a
    add a,96
    jp p,lone_near
    add a,96
lone_near:
    ld c,a
lone_table:
    ld b,0
    ld a,(bc)
    nextreg 0x52,a
    inc b
    ld a,(bc)
lone_band:
    add a,0
    ld d,a
    exx
    ld a,128
    sub a,h
    exx
    ld e,a
    ld a,d
    sbc a,0
    ld d,a
    ld a,0x1D
    out (0x6B),a
    ld a,e
    out (0x6B),a
    ld a,d
    out (0x6B),a
    ld a,0xA9
    out (0x6B),a
    dec iyl
    ld a,iyl
    out (0x6B),a
    ld a,0xCF
    out (0x6B),a
    ld a,0x87
    out (0x6B),a
    exx
    ld a,iyl
lone_last:
    cp a,0
    jp nz,lone_next
    jp pair_keep

twin_rows:
    and a,63
    ld (twin_last+1),a
    ld a,c
    dec a
    and a,63
    inc a
    ld iyl,a
    call pair_set
    ld hl,(pair_r_by+1)
    ld (twin_by+1),hl
    ld hl,(_edges)
twin_next:
    add ix,bc
    add hl,de
    ld a,ixh
    exx
twin_by:
    ld de,0
    add hl,de                   ; h2 = g
    ; an even row has the picture of the next one: move it by a pixel
    srl a
    ld c,a
    sbc a,a
    inc a
    ld e,a                      ; e2 = 1 for an even one
    ld a,c
    add a,96
    jp p,twin_near
    add a,96
twin_near:
    ld c,a
twin_table:
    ld b,0
    ld a,(bc)
    nextreg 0x52,a
    inc b
    ld a,(bc)
twin_band:
    add a,0
    ld d,a
    inc b
    ld a,(bc)                   ; the left edge in the picture
    add a,e
    ld iyh,a
    inc b
    ld a,(bc)                   ; the right one
    sub a,e
    ld b,a
    ld a,0x7D
    out (0x6B),a
    ; bc2 = right edge + g, with its sign
    ld a,h
    add a,a
    sbc a,a
    ld c,a
    ld a,b
    add a,h
    ld b,a
    ld a,c
    adc a,d
    ld e,a                      ; e2 and b2 = the address, less the length
    ld a,b
    exx
    sub a,h
    exx
    out (0x6B),a
    ld a,e
    sbc a,0
    out (0x6B),a
    exx
    ld a,h
    exx
    ld e,a                      ; e2 = the length
    out (0x6B),a
    xor a,a
    out (0x6B),a
    ld a,0xAD
    out (0x6B),a
    xor a,a
    out (0x6B),a
    dec iyl
    ld a,iyl
    out (0x6B),a
    ld a,0xCF
    out (0x6B),a
    ld a,0x87
    out (0x6B),a
    ld a,0x3D
    out (0x6B),a
    ld a,iyh
    sub a,h
    out (0x6B),a
    ld a,d
    sbc a,c
    out (0x6B),a
    xor a,a
    sub a,e
    out (0x6B),a
    ld a,0xA5
    out (0x6B),a
    ld a,e
    out (0x6B),a
    ld a,0xCF
    out (0x6B),a
    ld a,0x87
    out (0x6B),a
    exx
    ld a,iyl
twin_last:
    cp a,0
    jp nz,twin_next
    jp pair_keep

    ; whole rows leave the length and the low byte of B alone
rows_whole_ready:
    ld a,0x65
    out (0x6B),a
    xor a,a
    out (0x6B),a
    inc a
    out (0x6B),a
    ld a,0xA5
    out (0x6B),a
    xor a,a
    out (0x6B),a
    ret

rows_ground:
    ld a,(_row_band)
    rrca
    add a,0x60                  ; WIN_B
    ld (_put_ground),a
    ret

    ; A fork: the right edge of the left road and the left edge of the right one,
    ; each road from its own picture up to half way between them.
    ; hl2 = row of the picture, de2 = its step, b2 = rows, c2 = row of Layer 2
roads_ready:
    ld a,(_row_table+1)
    ld (roads_table+1),a
    ld a,(_row_band)
    or a,a
    jr z,roads_dark
    ld a,13                     ; FORK_BAND
roads_dark:
    ld (roads_band+1),a
    ld a,(_edges)
    ld (roads_part0+1),a
    ld a,(_edges+3)
    ld (roads_by0+1),a
    ld hl,(_edges+1)
    ld (roads_at0+1),hl
    ld hl,(_edges+4)
    ld (roads_step0+1),hl
    ld a,(_edges+6)
    ld (roads_part1+1),a
    ld a,(_edges+9)
    ld (roads_by1+1),a
    ld hl,(_edges+7)
    ld (roads_at1+1),hl
    ld hl,(_edges+10)
    ld (roads_step1+1),hl
    exx
    ld hl,(_row_t)
    ld de,(_row_t_by)
    ld a,(_row_n)
    ld b,a
    ld a,(_row_y)
    ld c,a
    exx
roads_next:
    exx
    dec c
    ld a,c
    cp a,63
    jp z,roads_half
roads_row:
    and a,63
    ld (roads_d1+1),a
    ld (roads_d2+1),a
    or a,a
    sbc hl,de
    ld a,h
    exx
    ; an even row has the picture of the next one, which is wider by a pixel and
    ; a half: move it to put a part of that on each side
    srl a
    ld l,a
    sbc a,a
    inc a
    ld (roads_even+1),a
    ld a,l
    add a,96
    jp p,roads_near
    add a,96
roads_near:
    ld l,a
roads_table:
    ld h,0
    ld a,(hl)
    nextreg 0x52,a
    inc h
    ld a,(hl)
roads_band:
    add a,0
    ld (roads_high1+1),a
    ld (roads_high2+1),a
    inc h
    ld c,(hl)                   ; c = column of the left edge
    inc h
    ld b,(hl)                   ; b = column of the right edge
roads_part0:
    ld a,0
roads_by0:
    add a,0
    ld (roads_part0+1),a
roads_at0:
    ld hl,0
roads_step0:
    ld de,0
    adc hl,de
    ld (roads_at0+1),hl
    push hl
roads_part1:
    ld a,0
roads_by1:
    add a,0
    ld (roads_part1+1),a
roads_at1:
    ld hl,0
roads_step1:
    ld de,0
    adc hl,de
    ld (roads_at1+1),hl
    pop de                      ; de = the edge of the left road, hl = of the right
roads_even:
    ld a,0
    add a,c
    ld c,a
    ld a,(roads_even+1)
    neg
    add a,b
    sub a,e
    ld b,a                      ; b = the column of the left picture at x 0,
    ld a,0                      ;   which can be under 0
    sbc a,d
    ld (roads_more1+1),a
    ld a,c
    sub a,l
    ld c,a                      ; c = the same of the right one
    ld a,0
    sbc a,h
    ld (roads_more2+1),a
    add hl,de
    sra h
    rr l                        ; hl = half way
    ld a,h
    or a,a
    jp z,roads_both
    ; only one of them is in view: the right one when hl is under 0
    ld l,0
    jp m,roads_second
    ld c,b
    ld a,(roads_more1+1)
    ld (roads_more2+1),a
    jp roads_second
roads_half:
    exx
    ld bc,0x123B
    ld a,0x4B                   ; L2_UPPER
    out (c),a
    exx
    ld a,63
    jp roads_row
roads_both:
    or a,l
    jp z,roads_second
    ld a,0x7D
    out (0x6B),a
    ld a,b
    out (0x6B),a
roads_high1:
    ld a,0
roads_more1:
    add a,0
    out (0x6B),a
    ld a,l
    out (0x6B),a
    xor a,a
    out (0x6B),a
    ld a,0xAD
    out (0x6B),a
    xor a,a
    out (0x6B),a
roads_d1:
    ld a,0
    out (0x6B),a
    ld a,0xCF
    out (0x6B),a
    ld a,0x87
    out (0x6B),a
    ; and the rest: the length is under 256 again, and the row the same
    ld a,0x3D
    out (0x6B),a
    ld a,c
    add a,l
    out (0x6B),a
    ld a,(roads_more2+1)
    ld e,a
    ld a,(roads_high1+1)
    adc a,e
    out (0x6B),a
    xor a,a
    sub a,l
    out (0x6B),a
    ld a,0xA5
    out (0x6B),a
    ld a,l
    out (0x6B),a
    ld a,0xCF
    out (0x6B),a
    ld a,0x87
    out (0x6B),a
    exx
    dec b
    exx
    jp nz,roads_next
    ret
roads_second:
    ; 256 - l pixels from column c + l to x l
    ld a,0x7D
    out (0x6B),a
    ld a,c
    add a,l
    out (0x6B),a
roads_high2:
    ld a,0
roads_more2:
    adc a,0
    out (0x6B),a
    xor a,a
    sub a,l
    out (0x6B),a
    ld a,0
    jr nz,roads_length
    inc a
roads_length:
    out (0x6B),a
    ld a,0xAD
    out (0x6B),a
    ld a,l
    out (0x6B),a
roads_d2:
    ld a,0
    out (0x6B),a
    ld a,0xCF
    out (0x6B),a
    ld a,0x87
    out (0x6B),a
    exx
    dec b
    exx
    jp nz,roads_next
    ret

    ; three or four parts
parts_ready:
    ld a,(_row_band)
    ld (parts_band+1),a
    ; what is beside the road beyond the end of a tunnel: wall, or the ground
    ; outside
    rrca
    add a,0x7D                  ; WIN_B + OUT_ROWS
    ld l,a
    ld a,(_in_tunnel)
    or a,a
    ld a,l
    jr nz,parts_outside
    ld a,0x7E                   ; WIN_B + WALL_ROW
parts_outside:
    ld (part_fill_from+1),a
parts_next:
    ; the row of Layer 2
    ld a,(_row_y)
    dec a
    ld (_row_y),a
    cp a,63
    jr nz,parts_half
    ld bc,0x123B
    ld a,0x4B                   ; L2_UPPER
    out (c),a
    ld a,63
parts_half:
    and a,63
    ld (part_d+1),a

    ; the row of the picture
    ld hl,(_row_t)
    ld de,(_row_t_by)
    or a,a
    sbc hl,de
    ld (_row_t),hl
    ld a,h
    ld hl,(_row_table)
    ld l,a
    ld a,(hl)
    nextreg 0x52,a
    inc h
    ld a,(hl)
parts_band:
    add a,0
    ld (part_high+1),a
    inc h
    ld a,(hl)
    ld (parts_left+1),a
    inc h
    ld a,(hl)
    ld (parts_right+1),a
    inc h
    ld a,(hl)
    ld (parts_edge+1),a

    ld a,(_edges+9)
    ld hl,_edges+6
    add a,(hl)
    ld (hl),a
    ld hl,(_edges+7)
    ld de,(_edges+10)
    adc hl,de
    ld (_edges+7),hl
    ld a,(_edges+15)
    ld hl,_edges+12
    add a,(hl)
    ld (hl),a
    ld hl,(_edges+13)
    ld de,(_edges+16)
    adc hl,de
    ld (_edges+13),hl
    ld a,(_edges+3)
    ld hl,_edges
    add a,(hl)
    ld (hl),a
    ld hl,(_edges+1)
    ld de,(_edges+4)
    adc hl,de
    ld (_edges+1),hl
    ld bc,0                     ; bc = where the row has got to
    ld a,(_row_kind)
    cp a,6
    jp z,parts_window
    cp a,3
    jp nz,parts_fork

    ; the left edge, then the road, then the right edge
    ld hl,(_edges+7)
    call parts_left
    add hl,a
    call part
    ld hl,(_edges+1)
    call parts_right
    ld hl,(_edges+13)
    ld a,(parts_edge+1)
    neg
    dec h
    add hl,a
    call part
    ld hl,(_edges+13)
parts_last:
    call parts_right
    ld hl,256
    call part
    ld hl,_row_n
    dec (hl)
    jp nz,parts_next
    ret

parts_window:
    ; ground, the road, its new right edge, and ground, from tunnel_left to
    ; tunnel_right; the kerb is t / 10 + 1 wide
    ld a,(_tunnel_low)
    ld l,a
    ld a,(_row_y)
    cp a,l
    jr c,parts_hidden
    ld bc,(_tunnel_left)
    ld a,(_row_t+1)
    ld d,a
    ld e,205
    mul d,e
    ld a,d
    rrca
    rrca
    rrca
    and a,31
    inc a
    ld (parts_kerb+1),a
    ld hl,(_edges+7)
    neg
    dec h
    add hl,a
    call part_window
    call part_fill
    ld hl,(_edges+7)
    call parts_left
    ld hl,(_edges+13)
    ld a,(parts_edge+1)
    neg
    dec h
    add hl,a
    call part_window
    call part
    ld hl,(_edges+13)
    call parts_right
    ld hl,(_edges+13)
parts_kerb:
    ld a,0
    add hl,a
    call part_window
    call part
    ld hl,(_tunnel_right)
    call part_fill
parts_hidden:
    ld hl,_row_n
    dec (hl)
    jp nz,parts_next
    ret

    ; hl = no more than tunnel_right; keeps the others
part_window:
    push de
    ld de,(_tunnel_right)
    or a,a
    sbc hl,de
    add hl,de
    jp m,part_window_in
    ex de,hl
part_window_in:
    pop de
    ret

    ; ground from x bc to hl
part_fill:
    ld a,h
    or a,a
    ret m
    jr z,part_fill_end
    ld hl,256
part_fill_end:
    or a,a
    sbc hl,bc
    ret c
    ret z
    ex de,hl
    ld a,0x7D
    out (0x6B),a
    xor a,a
    out (0x6B),a
part_fill_from:
    ld a,0
    out (0x6B),a
    ld a,e
    out (0x6B),a
    ld a,d
    out (0x6B),a
    ld a,0xAD
    out (0x6B),a
    ld a,c
    out (0x6B),a
    ld a,(part_d+1)
    out (0x6B),a
    ld a,0xCF
    out (0x6B),a
    ld a,0x87
    out (0x6B),a
    ex de,hl
    add hl,bc
    ld b,h
    ld c,l
    ret

parts_fork:
    ld a,(_edges+21)
    ld hl,_edges+18
    add a,(hl)
    ld (hl),a
    ld hl,(_edges+19)
    ld de,(_edges+22)
    adc hl,de
    ld (_edges+19),hl
    ; is there ground between the two roads?
    ld hl,(_edges+13)
    ld de,(_edges+7)
    or a,a
    sbc hl,de
    jp m,parts_join
    ld a,h
    or a,l
    jr z,parts_join
    ld hl,(_edges+1)
    call parts_left
    ld hl,(_edges+7)
    ld a,(parts_edge+1)
    neg
    dec h
    add hl,a
    call part
    ld hl,(_edges+7)
    call parts_right
    push de
    ld hl,(_edges+13)
    ld de,(_edges+7)
    add hl,de
    sra h
    rr l
    pop de
    call part
    ld hl,(_edges+13)
    call parts_left
    add hl,a
    call part
    ld hl,(_edges+19)
    jp parts_last
parts_join:
    ld hl,(_edges+1)
    call parts_left
    ld hl,(_edges+7)
    call part
    ld hl,(_edges+19)
    jp parts_last

    ; de = the column at x 0, for the road with its right edge at hl
parts_right:
    ld a,0
    sub a,l
    ld e,a
    ld a,1
    sbc a,h
    ld d,a
    ret
    ; the same for its left edge; a = the width of the edge line
parts_left:
    ld a,0
    sub a,l
    ld e,a
    ld a,0
    sbc a,h
    ld d,a
parts_edge:
    ld a,0
    ret

    ; Copies from x bc to hl, de being the column of the picture at x 0, and
    ; moves bc on.
part:
    ld a,h
    or a,a
    ret m
    jr z,part_end
    ld hl,256
part_end:
    push hl
    add hl,de                   ; the column after the last one
    ld a,h
    cp a,2
    jr nc,part_after
part_in:
    pop hl
    or a,a
    sbc hl,bc
    ret c
    ret z
    ex de,hl
    add hl,bc                   ; hl = column, de = length
    bit 7,h
    jr nz,part_before
    ld a,0x7D
    out (0x6B),a
    ld a,l
    out (0x6B),a
    ld a,h
part_high:
    add a,0
    out (0x6B),a
    ld a,e
    out (0x6B),a
    ld a,d
    out (0x6B),a
    ld a,0xAD
    out (0x6B),a
    ld a,c
    out (0x6B),a
part_d:
    ld a,0
    out (0x6B),a
    ld a,0xCF
    out (0x6B),a
    ld a,0x87
    out (0x6B),a
    ex de,hl
    add hl,bc
    ld b,h
    ld c,l
    ret
part_after:
    ; the picture ends at column 512
    jr nz,part_slow
    ld a,l
    or a,a
    jr z,part_in
part_slow:
    pop hl
    or a,a
    sbc hl,bc
    ret c
    ret z
    add hl,bc
    jr part_ground
part_before:
    or a,a
    sbc hl,bc                   ; the column at x 0 again
    ex de,hl
    add hl,bc
part_ground:
    push hl
    push de
    ld (_put_x),bc
    ld a,(part_high+1)
    ld (_put_high),a
    ld a,(part_d+1)
    ld (_put_d),a
    ld a,(_row_t+1)
    call rows_ground
    pop de
    pop hl
    call _put
    ld bc,(_put_x)
    ret
__endasm;
}

/*
static void rows(void)
{
    uint8_t t, i;
    int16_t left, right, from, to;

    do {
        --row_y;
        row_t -= row_t_by;
        t = row_t >> 8;
        for (i = 0; i < 4; ++i)
            edges[i].at += edges[i].by;         // 24 bits
        put_high = row_table[256 + row_surface + t] + row_band;
        // each part: put(end, column of its edge in the picture - x of the edge)
        ROW_WHOLE:  the road, from its middle, over all of the row
        ROW_RIGHT:  the road up to its new right edge, then that edge
        ROW_LEFT:   the new left edge, then the road
        ROW_CLOSED: left edge, road, right edge
        ROW_FORK:   left road, its inner edge, the other inner edge, right road
        ROW_ROADS:  each road, from its own picture
        ROW_JOINED: the left road to half way, then the right road
    } while (--row_n);
}
*/

/* Copies n whole rows upwards from the same place or from rows that are
 * `stride` apart, in the page at WIN_B. */
static uint16_t band_from;
static uint16_t band_stride;

static void band(uint8_t n) __naked __z88dk_fastcall __preserves_regs(iyl,iyh)
{
    (void)n;
__asm
    inc l
    dec l
    ret z
    push ix
    ld a,l
    ld ixl,a
    ld a,0x65
    out (0x6B),a
    xor a,a
    out (0x6B),a
    inc a
    out (0x6B),a
    ld a,0xA5
    out (0x6B),a
    xor a,a
    out (0x6B),a
    ld hl,(_band_from)
    ld de,(_band_stride)
band_next:
    ld a,(_row_y)
    dec a
    ld (_row_y),a
    cp a,63
    jr nz,band_half
    ld bc,0x123B
    ld a,0x4B
    out (c),a
    ld a,63
band_half:
    and a,63
    ld c,a
    ld a,0x1D
    out (0x6B),a
    ld a,l
    out (0x6B),a
    ld a,h
    out (0x6B),a
    ld a,0xA9
    out (0x6B),a
    ld a,c
    out (0x6B),a
    ld a,0xCF
    out (0x6B),a
    ld a,0x87
    out (0x6B),a
    or a,a
    sbc hl,de
    dec ixl
    jr nz,band_next
    pop ix
    ret
__endasm;
}

/* An edge over the rows of the segment before seg_d, set_skip of which are
 * behind a hill. x has its place at each boundary, in 1/16 pixels. The first
 * row is half a row up. */
static uint16_t set_recip;              /* 65536 / rows */
static uint8_t set_skip;
static uint8_t seg_all;                 /* rows of the segment */
static uint8_t seg_d;                   /* twice the segment's number, plus 2 */

static void edge_set(edge_t *e, const int16_t *x) __naked __z88dk_callee __preserves_regs(iyl,iyh)
{
    (void)e;
    (void)x;
__asm
    pop bc
    pop de
    pop hl
    push bc
edge_along:
    ; de = e, hl = x
    push de
    ld a,(_seg_d)
    add hl,a
    ld d,(hl)                   ; the second byte of x1 is one more
    inc hl
    ld a,(hl)
    dec hl
    ld e,d
    ld d,a                      ; de = x1
    dec hl
    ld a,(hl)
    dec hl
    ld l,(hl)
    ld h,a                      ; hl = x0
    ld a,(_seg_all)
    dec a
    jp z,edge_one
    ex de,hl
    push de                     ; x0
    or a,a
    sbc hl,de                   ; hl = the way it goes
    ld a,h
    ld (edge_sign+1),a
    or a,a
    jp p,edge_plus
    xor a,a
    sub a,l
    ld l,a
    ld a,0
    sbc a,h
    ld h,a
edge_plus:
    ld bc,(_set_recip)
    cp a,16
    jr nc,edge_far
    ; 16 times that / rows is the move of a row in 8.8 pixels
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    call edge_times
edge_move:
    ld b,0
edge_sign:
    ld a,0
    or a,a
    jp p,edge_start
    xor a,a
    sub a,l
    ld l,a
    ld a,b
    sbc a,h
    ld h,a
    sbc a,a
    ld b,a
edge_start:
    ; b:hl = the move; de:c = x0 and half a pixel
    pop de
    push bc
    ld a,e
    ld b,4
    bsra de,b
    pop bc
    swapnib
    and a,0xF0
    add a,128
    ld c,a
    jr nc,edge_half
    inc de
edge_half:
    ; less half a move
    push hl
    ld a,b
    rra
    rr h
    rr l
    ld a,c
    sub a,l
    ld c,a
    ld a,e
    sbc a,h
    ld e,a
    ld a,d
    sbc a,b
    ld d,a
    pop hl
    ld a,(_set_skip)
    or a,a
    jr nz,edge_skip
edge_end:
    ex (sp),hl                  ; hl = e
    ld (hl),c
    inc hl
    ld (hl),e
    inc hl
    ld (hl),d
    inc hl
    pop de
    ld (hl),e
    inc hl
    ld (hl),d
    inc hl
    ld (hl),b
    ret
edge_skip:
    ex af,af'
    ld a,c
    add a,l
    ld c,a
    ld a,e
    adc a,h
    ld e,a
    ld a,d
    adc a,b
    ld d,a
    ex af,af'
    dec a
    jr nz,edge_skip
    jr edge_end

edge_far:
    ; over 256 pixels: 16 times the other number, or the product
    ld a,(_seg_all)
    cp a,16
    jr c,edge_far_few
    push de
    ld e,c
    ld d,b
    ld b,4
    bsla de,b
    ld b,d
    ld c,e
    pop de
    call edge_times
    jr edge_move
edge_far_few:
    call edge_times
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    jr edge_move

edge_one:
    ; one row: half way, and no move
    add hl,de                   ; 1/32 pixels
    ld a,l
    ld d,h
    ld e,l
    ld b,5
    bsra de,b
    and a,31
    add a,a
    add a,a
    add a,a
    pop hl
    ld (hl),a
    inc hl
    ld (hl),e
    inc hl
    ld (hl),d
    xor a,a
    inc hl
    ld (hl),a
    inc hl
    ld (hl),a
    inc hl
    ld (hl),a
    ret

    ; hl = hl * bc / 65536, 1 less at the most
edge_times:
    ld d,l
    ld e,b
    mul d,e
    ld a,d
    ld d,h
    ld e,c
    mul d,e
    ld l,d
    ld d,h
    ld h,0
    ld e,b
    mul d,e
    add hl,de
    add hl,a
    ret
__endasm;
}

/*
static void edge_set(edge_t *e, const int16_t *x)
{
    int32_t at, by;
    uint8_t d = (seg_d >> 1) - 1, skip = set_skip;

    by = ((int32_t)(x[d + 1] - x[d]) << 4) / seg_all;
    at = ((int32_t)x[d] << 4) + 128 - (by >> 1);
    while (skip--)
        at += by;
    e->at.part = (uint8_t)at;
    e->at.x = (int16_t)(at >> 8);
    e->by.part = (uint8_t)by;
    e->by.x = (int16_t)(by >> 8);
}
*/

static uint8_t seg_low;                 /* the row under the next one to draw */

/* Finds the rows of the next segment that shows any, from seg_d on, and sets
 * row_n, row_t, row_t_by, set_recip, set_skip and seg_all. Returns 0 after the
 * last segment. */
static uint8_t seg_rows(void) __naked __preserves_regs(iyl,iyh)
{
__asm
seg_rows_next:
    ld a,(_seg_d)
    cp a,42                     ; 2 * DEPTHS
    ld l,0
    ret nc
    add a,2
    ld (_seg_d),a
    ld hl,_proj_y
    add hl,a
    ld e,(hl)
    inc hl
    ld d,(hl)                   ; de = its far row
    ld a,d
    or a,a
    jr z,seg_rows_in
    jp p,seg_rows_next          ; under the playfield
    ld de,1
seg_rows_in:
    ld a,e
    or a,a
    jr nz,seg_rows_top
    inc e
seg_rows_top:
    ld a,(_seg_low)
    cp a,e
    jr c,seg_rows_next          ; behind a hill
    jr z,seg_rows_next
    ld b,a                      ; b = the rows drawn end here
    dec hl
    dec hl
    ld a,(hl)
    dec hl
    ld l,(hl)
    ld h,a                      ; hl = its near row
    or a,a
    sbc hl,de
    jp m,seg_rows_next
    ld a,h
    or a,a
    jr nz,seg_rows_long
    ld a,l
    or a,a
    jr z,seg_rows_next
    cp a,128
    jr c,seg_rows_all
seg_rows_long:
    ld a,127
seg_rows_all:
    ld c,a                      ; c = all of its rows
    ld (_seg_all),a
    ld a,b
    sub a,e
    ld b,a                      ; b = those in view
    ld a,c
    sub a,b
    jr nc,seg_rows_skip
    ld b,c                      ; a gap under it: draw what there is
    xor a,a
seg_rows_skip:
    ld (_set_skip),a
    ld a,b
    ld (_row_n),a
    ld a,e
    ld (_seg_low),a
    ; the picture rows
    ld a,(_seg_d)
    ld hl,_proj_s
    add hl,a
    ld e,(hl)
    inc hl
    ld d,(hl)
    push de
    dec hl
    dec hl
    ld d,(hl)
    dec hl
    ld e,(hl)
    pop hl
    ld a,c
    cp a,1
    jr nz,seg_rows_many
    ; one row: half way
    add hl,de
    rr h
    rr l
    add hl,128
    ld (_row_t),hl
    ld hl,0
    ld (_row_t_by),hl
    ld l,1
    ret
seg_rows_many:
    push de
    ex de,hl
    or a,a
    sbc hl,de
    ex de,hl                    ; de = the way through the picture
    ld hl,_recip
    ld b,0
    add hl,bc
    add hl,bc
    ld c,(hl)
    inc hl
    ld b,(hl)
    ld (_set_recip),bc
    push bc
    push de
    call _mulhi
    ld (_row_t_by),hl
    pop de
    ld b,h
    ld c,l
    srl h
    rr l
    add hl,de
    ld a,(_set_skip)
    or a,a
    jr z,seg_rows_end
seg_rows_less:
    or a,a
    sbc hl,bc
    dec a
    jr nz,seg_rows_less
seg_rows_end:
    add hl,128                  ; to the nearest picture
    ld (_row_t),hl
    ld l,1
    ret
__endasm;
}

/*
static uint8_t seg_rows(void)
{
    int16_t near, far;
    uint8_t d;

    while (seg_d < 2 * DEPTHS) {
        d = seg_d >> 1;
        seg_d += 2;
        near = proj_y[d];
        far = proj_y[d + 1] < 1 ? 1 : proj_y[d + 1];
        if (far >= seg_low || near <= far)
            continue;
        seg_all = near - far > 127 ? 127 : near - far;
        set_skip = near > seg_low ? near - seg_low : 0;
        row_n = seg_all - set_skip;
        seg_low = far;
        set_recip = recip[seg_all];
        row_t_by = mulhi(proj_s[d] - proj_s[d + 1], set_recip);
        row_t = proj_s[d] + row_t_by / 2 - row_t_by * set_skip + 128;
        return 1;
    }
    return 0;
}
*/

/* An edge with its kerb is out of view past these, 1/16 pixel. */
#define OUT_LEFT      (-12 * 16)
#define OUT_RIGHT     ((256 + 12) * 16)

/* Is what shows of each road at boundary d in its picture, or in the ground up
 * to 128 pixels beside it, with half way between them in view? The two can touch: each hides the other's inner edge. */
static uint8_t roads_fit(uint8_t d) __naked __z88dk_fastcall __preserves_regs(iyl,iyh)
{
    (void)d;
__asm
    ld a,l
    add a,a
    ld hl,_proj_w
    add hl,a
    ld c,(hl)
    inc hl
    ld b,(hl)
    srl b
    rr c
    srl b
    rr c                        ; bc = half of a road, 1/16 pixels
    ld hl,_gore_right
    add hl,a
    ld e,(hl)
    inc hl
    ld d,(hl)                   ; de = the left edge of the right road
    ld hl,_road_middle
    add hl,a
    ld a,(hl)
    inc hl
    ld h,(hl)
    ld l,a                      ; hl = the right edge of the left one
    ; with both on the screen, all the rest is true
    ld a,h
    or a,d
    cp a,16
    jr nc,roads_fit_look
    ld a,h
    or a,a
    jr z,roads_fit_look
    ld l,1
    ret
roads_fit_look:
    push de
    push hl
    add hl,de
    sra h
    rr l                        ; half way: 16 to 4079
    ld a,h
    dec a
    cp a,15
    jr nc,roads_fit_not2
    pop de
    push de
    or a,a
    sbc hl,de                   ; from the edge to there
    jp m,roads_fit_touch
    add hl,bc
    ld a,h
    cp a,15                     ; 240 pixels
    jr nc,roads_fit_not2
roads_fit_touch:
    pop hl
    or a,a
    sbc hl,bc                   ; the middle of the left road
    ld de,0xF100                ; -240 * 16
    add hl,de
    bit 7,h
    pop hl
    jr z,roads_fit_not
    add hl,bc                   ; and of the right one
    bit 7,h
    ld l,1
    ret z
roads_fit_not:
    ld l,0
    ret
roads_fit_not2:
    pop hl
    pop hl
    ld l,0
    ret
__endasm;
}

/*
static uint8_t roads_fit(uint8_t d)
{
    int16_t left = gore_left[d], right = gore_right[d], middle = (left + right) >> 1;
    uint16_t half = (uint16_t)proj_w[d] >> 2;           // of a road

    return middle >= 256 && middle < 4096 && middle - left + half < 240 * 16 &&
           right + half >= 0 && left - half < 240 * 16;
}
*/

/* The rows of a segment of a fork that is not ROW_ROADS: often only one of the
 * two roads is in view. */
static uint8_t fork_fits;               /* roads_fit of the last boundary; 0xFF
                                           before the first one */
static uint8_t fork_kind(void)
{
    uint8_t d = (uint8_t)(seg_d >> 1) - 1;
    const int16_t *p = gore_right + d;

    if (p[0] > OUT_RIGHT && p[1] > OUT_RIGHT)
        return ROW_RIGHT;
    p = gore_left + d;
    if (p[0] < OUT_LEFT && p[1] < OUT_LEFT)
        return ROW_LEFT;
    if (p[0] >= gore_right[d] && p[1] >= gore_right[d + 1])
        return ROW_JOINED;
    return ROW_FORK;
}

/* Draws every segment that shows, from the nearest one. */
static void segments(void) __naked __preserves_regs(iyl,iyh)
{
__asm
    call _seg_rows
    ld a,l
    or a,a
    ret z
    ld a,(_seg_d)
    srl a
    dec a
    ld c,a                      ; c = the segment
    ld hl,_kinds
    add hl,a
    ld a,(hl)
    ld (_row_kind),a
    ld a,(_ring_at)
    add a,c
    ld b,a
    and a,2
    ld (_row_band),a
    ld a,b
    and a,31
    ld hl,_ring_lanes
    add hl,a
    ld a,(hl)
    and a,0xE1
    cp a,0xC1                   ; a dirt track
    ld a,0
    jr nz,segments_paved
    ld a,128                    ; ROW_SURFACE
segments_paved:
    ld (_row_surface),a
    ld a,(_seg_low)
    ld hl,_row_n
    add a,(hl)
    ld (_row_y),a
    ld a,(_row_kind)
    cp a,4
    jp z,segments_fork
    or a,a
    jr nz,segments_closed
    ld a,(_seg_all)
    dec a
    jr z,segments_one
segments_whole:
    ld hl,_road_middle
    jr segments_first
segments_closed:
    cp a,3
    jr nc,segments_closed_all
    ld a,(_seg_all)
    dec a
    jr nz,segments_closed_all
    ld a,(_seg_low)
    cp a,63
    jr nc,segments_closed_all
    call one_two
    jp _segments
segments_closed_all:
    ld a,(_row_kind)
    cp a,3
    jr nc,segments_closed_long
    call pair_look
    jp c,pair_draw
segments_closed_long:
    ld a,(_row_kind)
    ld hl,_closed_left
    dec a
    jr z,segments_first         ; ROW_RIGHT
    ld hl,_proj_x
segments_first:
    ld de,_edges
    call edge_along
    ld a,(_row_kind)
    or a,a
    jp z,segments_rows
    ld de,_edges+6
    dec a
    jp z,segments_right         ; ROW_RIGHT
    ld hl,_closed_left
    dec a
    jp z,segments_last          ; ROW_LEFT
    call edge_along
    ld de,_edges+12
segments_right:
    ld hl,_closed_right
segments_last:
    call edge_along
segments_rows:
    call _rows
    jp _segments

    ; A segment with one row, as the far ones have: straight to the copy, if the
    ; row is in the upper half
segments_one:
    ld a,(_seg_low)
    cp a,63
    jr nc,segments_whole
    ld hl,_road_middle
    call one_edge
    xor a,a
    sub a,l
    ld l,a
    ld a,1
    sbc a,h
    ld h,a                      ; hl = the column at x 0
    jr z,segments_one_in
    dec a
    or a,l
    jr nz,segments_whole
segments_one_in:
    push hl
    ld a,(_row_surface)
    ld l,a
    ld a,(_row_t+1)
    add a,l
    ld hl,(_row_table)
    ld l,a
    ld a,(hl)
    nextreg 0x52,a
    inc h
    ld a,(_row_band)
    add a,(hl)
    pop hl
    add a,h
    ld h,a
    ld bc,0x123B
    ld a,0x4B                   ; L2_UPPER
    out (c),a
    ld a,0x7D
    out (0x6B),a
    ld a,l
    out (0x6B),a
    ld a,h
    out (0x6B),a
    xor a,a
    out (0x6B),a
    inc a
    out (0x6B),a
    ld a,0xAD
    out (0x6B),a
    xor a,a
    out (0x6B),a
    ld a,(_seg_low)
    out (0x6B),a
    ld a,0xCF
    out (0x6B),a
    ld a,0x87
    out (0x6B),a
    jp _segments

    ; hl = where the edge at hl is in the middle of this segment, pixels
one_edge:
    ld a,(_seg_d)
    add hl,a
    ld e,(hl)
    inc hl
    ld d,(hl)
    dec hl
    dec hl
    ld a,(hl)
    dec hl
    ld l,(hl)
    ld h,a
    add hl,de
    ex de,hl
    ld b,5
    bsra de,b
    ex de,hl
    ret

    ; One row of ROW_RIGHT or ROW_LEFT, by the end of the code in rows(). a = the
    ; row
one_two:
    push ix
    ld (two_d1+1),a
    ld (two_d2+1),a
    ld bc,0x123B
    ld a,0x4B
    out (c),a
    ld a,(_row_t+1)
    ld hl,(_row_table)
    ld l,a
    ld a,(hl)
    nextreg 0x52,a
    inc h
    ld a,(_row_band)
    add a,(hl)
    ld (two_high1+1),a
    ld (two_high2+1),a
    inc h
    ld c,(hl)
    inc h
    ld b,(hl)
    inc h
    ld a,(hl)
    ld ixl,a
    push bc
    ld a,(_row_kind)
    dec a
    jr nz,one_two_left
    ld hl,_closed_left
    call one_edge
    pop bc
    ld a,c
    sub a,l
    ld e,a
    ld a,0
    sbc a,h
    ld d,a
    push de                     ; the column at x 0 of the road
    push bc
    ld hl,_closed_right
    call one_edge
    pop bc
    exx
    ld b,1
    exx
    jp two_right
one_two_left:
    ld hl,_proj_x
    call one_edge
    pop bc
    ld a,b
    sub a,l
    ld e,a
    ld a,1
    sbc a,h
    ld d,a
    push de
    push bc
    ld hl,_closed_left
    call one_edge
    pop bc
    exx
    ld b,1
    exx
    jp two_left

    ; the same for ROW_ROADS
segments_one_roads:
    ld (roads_d1+1),a
    ld (roads_d2+1),a
    ld bc,0x123B
    ld a,0x4B
    out (c),a
    ld a,(_row_t+1)
    srl a
    ld l,a
    sbc a,a
    inc a
    ld (roads_even+1),a
    ld a,l
    add a,96
    jp p,segments_one_near
    add a,96
segments_one_near:
    ld hl,(_row_table)
    ld l,a
    ld a,(hl)
    nextreg 0x52,a
    inc h
    ld a,(_row_band)
    or a,a
    jr z,segments_one_dark
    ld a,13                     ; FORK_BAND
segments_one_dark:
    add a,(hl)
    ld (roads_high1+1),a
    ld (roads_high2+1),a
    inc h
    ld c,(hl)
    inc h
    ld b,(hl)
    push bc
    ld hl,_road_middle
    call one_edge
    push hl
    ld hl,_gore_right
    call one_edge
    pop de
    pop bc
    exx
    ld b,1
    exx
    call roads_even
    jp _segments

segments_fork:
    ld a,(_fork_fits)
    inc a
    jp nz,segments_fork_near
    ; the first segment: nobody has looked at its near end
    ld a,(_seg_d)
    srl a
    dec a
    ld l,a
    call _roads_fit
    ld a,l
    ld (_fork_fits),a
segments_fork_near:
    ld a,(_seg_d)
    srl a
    ld l,a
    call _roads_fit
    ld a,(_fork_fits)           ; the same for its near boundary
    ld h,a
    ld a,l
    ld (_fork_fits),a
    and a,h
    jp z,segments_fork_look
    ld a,(_seg_all)
    dec a
    jp nz,segments_roads
    ld a,(_seg_low)
    cp a,63
    jp c,segments_one_roads
segments_roads:
    ld a,5                      ; ROW_ROADS
    ld (_row_kind),a
    ld a,(_seg_all)
    dec a
    jp z,segments_roads_long
    call twin_draw
    jp c,_segments
segments_roads_long:
    ld hl,_road_middle
    ld de,_edges
    call edge_along
    ld hl,_gore_right
    ld de,_edges+6
    jp segments_last
segments_fork_look:
    call lone_draw
    jp c,_segments
    call _fork_kind
    ld a,l
    ld (_row_kind),a
    cp a,3
    jp nc,segments_fork_both
    dec a
    ld hl,_road_left
    ld de,_road_middle
    jp z,segments_fork_one
    ld hl,_gore_right
    ld de,_proj_x2
segments_fork_one:
    ld bc,(_pair_a)
    ld (_pair_a),hl
    ld (_pair_b),de
    or a,a
    sbc hl,bc
    jp z,segments_fork_same
    ld a,0xFF                   ; other edges than those of the last segment
    ld (_pair_seen),a
segments_fork_same:
    call pair_look
    jp c,pair_draw
    ld a,(_row_kind)
    cp a,2
    jp z,segments_fork_right
segments_fork_both:
    ld hl,_road_left
    ld de,_edges
    call edge_along
    ld de,_edges+6
    ld hl,_road_middle
    ld a,(_row_kind)
    dec a
    jp z,segments_last          ; the left road
    cp a,6
    jp nz,segments_fork_apart
    ld hl,_proj_x2              ; ROW_JOINED
    jp segments_last
segments_fork_apart:
    call edge_along
    ld hl,_gore_right
    ld de,_edges+12
    call edge_along
    ld hl,_proj_x2
    ld de,_edges+18
    jp segments_last
segments_fork_right:
    ld hl,_proj_x2
    ld de,_edges
    call edge_along
    ld hl,_gore_right
    ld de,_edges+6
    jp segments_last
__endasm;
}

/*
static void segments(void)
{
    uint8_t d;

    while (seg_rows()) {
        d = (seg_d >> 1) - 1;
        row_kind = kinds[d];
        row_band = (ring_at + d) & 2;
        row_surface = (ring_lanes[(ring_at + d) & RING_MASK] & LANE_FORK) == 0xC1 ? ROW_SURFACE : 0;
        row_y = seg_low + row_n;
        edge_set(&edges[0], road_middle);       // or the edge that shows
        // the edges of that kind of row, as at edges[]
        rows();
    }
}
*/

static uint8_t sky_rows[2];             /* rows of sky in each Layer 2 */
static uint8_t wall_rows[2];            /*   or of wall */
static uint8_t road_top[2];             /* the row that its road started at */
static uint8_t front_top;               /* the top row of the last front */
#define WALL_STEP     12
/* Where the backdrop is in each Layer 2: its place sideways, its foot, and the
 * row that the road starts at. Nothing else draws on it. */
static uint8_t back_x[2], back_base[2], back_low[2];
#define NO_BACKDROP   0xFF

/* A whole backdrop that moves is sprites, over sky, and costs less than its copy.
 * When it has stood still for some pictures, or the ground cuts it, it is on
 * Layer 2. */
#define BACK_WIDTH    80
#define BACK_SPRITES  34                /* that it needs at the most */
#define BACK_STILL    10
static uint8_t back_up;                 /* it is sprites in this picture */
static uint8_t back_was_x, back_was_y, back_still;

void backdrop_place(void)
{
    int16_t x, low = proj_clip[DEPTHS];

    back_up = 0;
    thing_y = 127 - (backdrop_y >> 8);
    if (low < 1)
        low = 1;
    if (thing_y < low)
        thing_y = low;
    if (backdrop_x != back_was_x || (uint8_t)thing_y != back_was_y) {
        back_was_x = backdrop_x;
        back_was_y = (uint8_t)thing_y;
        back_still = 0;
    } else if (back_still < BACK_STILL) {
        ++back_still;
    }
    if (back_still == BACK_STILL || thing_y > low || in_tunnel || tunnel_end || sprite_n > SPRITES - BACK_SPRITES)
        return;
    back_up = 1;
    if (backdrop_put(backdrop_x))
        return;
    thing_clip = (uint8_t)low;
    thing_flip = 0;
    for (x = -(int16_t)backdrop_x; x < 256; x += BACK_WIDTH) {
        thing_x = x;
        thing_put(THING_BACKDROP, 0);
    }
}

void road_draw(void)
{
    int16_t y0, low;
    uint8_t all, skip, base, half;

    dma_ready();
    ZXN_WRITE_MMU3(PAGE_GROUND);
    IO_123B = L2_LOWER;
    row_y = seg_low = (uint8_t)(ROAD_TOP + ROAD_ROWS);
    seg_d = 0;
    fork_fits = 0xFF;
    pair_a = closed_left;
    pair_b = closed_right;
    pair_seen = 0xFF;

    segments();
    low = seg_low;
    row_y = seg_low;

    half = ZXN_READ_REG(REG_LAYER_2_SHADOW_RAM_PAGE) == L2_BANK;
    if (in_tunnel) {
        /* only wall over the road, and it stays there */
        sky_rows[half] = 0;
        back_x[half] = NO_BACKDROP;
        all = row_y;
        skip = wall_rows[half];
        band_stride = 0;
        band_from = WIN_B;                  /* ground, which has its colour */
        base = road_top[half];
        road_top[half] = all;
        if (all <= skip) {
            wall_rows[half] = all;
            return;
        }
        /* The blocks of the front have the colour of the wall now. So only where
         * the road was needs wall at once, and the rest gets it bit by bit. */
        if (front_top)
            base = skip;
        if (all > base) {
            if (base < skip)
                base = skip;
            band(all - base);
            all = base;
        }
        if (all > skip) {
            if ((uint8_t)(all - skip) > WALL_STEP)
                all = skip + WALL_STEP;
            row_y = all;
            band(all - skip);
        }
        wall_rows[half] = all == base ? road_top[half] : all;
        return;
    }
    wall_rows[half] = 0;
    road_top[half] = row_y;
    front_top = tunnel_end ? tunnel_high : 1;

    /* the backdrop stands on the horizon, and lower ground shows less of it */
    y0 = 127 - (backdrop_y >> 8);
    if (y0 < low)
        y0 = low;
    all = 24;
    base = 23;
    if (y0 > low) {
        skip = (uint8_t)(y0 - low);
        if (skip >= 24)
            all = 0;
        else
            all -= skip;
        base -= skip;
    }
    if (all > low)
        all = (uint8_t)low;
    if (back_up) {
        all = 0;
        back_x[half] = NO_BACKDROP;
    }
    if (tunnel_end) {
        back_x[half] = NO_BACKDROP;
        if (tunnel_high <= (uint8_t)(low - all)) {
            /* the front hides all of it, and some of the sky */
            if (sky_rows[half] > tunnel_high)
                sky_rows[half] = tunnel_high;
            return;
        }
        tunnel_fresh = 1;
    }
    if (back_up) {
        /* the sprites are over the sky, and hide what is under their solid rows */
        row_y = row_y > back_solid ? row_y - back_solid : 0;
    } else if (backdrop_x == back_x[half] && base == back_base[half] && (uint8_t)low == back_low[half]) {
        row_y -= all;
    } else {
        ZXN_WRITE_MMU3(PAGE_BACKDROP);
        band_stride = 336;
        band_from = WIN_B + base * 336 + backdrop_x;
        band(all);
    }
    if (!tunnel_end && !back_up)
        back_x[half] = backdrop_x;
    back_base[half] = base;
    back_low[half] = (uint8_t)low;
    /* Nothing else draws on the sky, so only new rows of it need drawing: those
     * under the lowest row that this buffer had it on. */
    all = row_y;
    skip = sky_rows[half];
    sky_rows[half] = all;
    if (all > skip) {
        ZXN_WRITE_MMU3(PAGE_GROUND);
        band_stride = 0;
        band_from = WIN_B + SKY_ROW;
        band(all - skip);
    }
}

void *road_reset(void)
{
    sky_rows[0] = sky_rows[1] = 0;
    wall_rows[0] = wall_rows[1] = 0;
    back_x[0] = back_x[1] = NO_BACKDROP;
    return 0;
}

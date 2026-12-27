/* Pictures on the hidden playfield, at any size: for the sprite tiles.
 *
 * columns() writes the code that draws one row: an LDIX for each pixel to
 * draw, which skips the transparent colour, and an INC HL for each pixel of
 * the picture to leave out. lines() runs that code for each row and steps
 * through the rows of the picture in the same way. */
#include <stdint.h>
#include <arch/zxn.h>

#include "game/game.h"
#include "game/view.h"

int16_t spr_x, spr_bottom;
static const int16_t spr_clip = 128;
uint8_t spr_w, spr_h, spr_flip;

#define CODE_MAX  420

static uint8_t code[CODE_MAX];
static uint16_t code_step;      /* pixels of the picture to a drawn one, 8.8 */
static uint16_t code_at;        /* the first one, 8.8 */
static uint8_t code_n;          /* pixels to draw */
static uint8_t code_back;       /* 1: from right to left in the picture */

static uint16_t line_from;      /* the first row's first pixel, at WIN_A */
static uint16_t line_less;      /* bytes back to the next row, */
static uint16_t line_more;      /*   and with one row more */
static uint8_t line_part;       /* fraction of the first row, and */
static uint8_t line_step;       /*   of the step */
static uint8_t line_n;
static uint8_t line_y;          /* playfield row */
static uint8_t line_x;

static void columns(void) __naked __preserves_regs(iyl,iyh)
{
__asm
    ld a,(_code_back)
    or a,a
    ld bc,0xA423                ; LDIX and INC HL
    ld a,0x2B                   ; DEC HL, to use a pixel again
    jr z,columns_way
    ld bc,0xAC2B                ; LDDX and DEC HL
    ld a,0x23
columns_way:
    ld (columns_again+1),a
    ld a,b
    ld (columns_op+1),a
    ld a,c
    ld (columns_skip+1),a
    ld de,(_code_step)
    ld a,(_code_at)
    ld c,a                      ; c = fraction
    ld a,(_code_n)
    ld b,a
    ld hl,_code
columns_next:
    ld (hl),0xED
    inc hl
columns_op:
    ld (hl),0xA4
    inc hl
    ld a,c
    add a,e
    ld c,a
    ld a,d
    adc a,0                     ; a = pixels to move on
    jr z,columns_again
    dec a
    jr z,columns_done
columns_skip:
    ld (hl),0x23
    inc hl
    dec a
    jr nz,columns_skip
columns_done:
    djnz columns_next
    ld (hl),0xC9
    ret
columns_again:
    ld (hl),0x2B
    inc hl
    djnz columns_next
    ld (hl),0xC9
    ret
__endasm;
}

/*
static void columns(void)
{
    uint8_t *p = code, n = code_n, part = (uint8_t)code_at, move;
    uint16_t sum;

    do {
        *p++ = 0xED;
        *p++ = code_back ? 0xAC : 0xA4;
        sum = part + code_step;
        part = (uint8_t)sum;
        move = sum >> 8;
        if (!move)
            *p++ = code_back ? 0x23 : 0x2B;
        while (move > 1) {
            *p++ = code_back ? 0x2B : 0x23;
            --move;
        }
    } while (--n);
    *p = 0xC9;
}
*/

static void lines(void) __naked __preserves_regs(iyl,iyh)
{
__asm
    push ix
    ld a,(_line_x)
    ld (lines_x+1),a
    ld a,(_line_step)
    ld (lines_step+1),a
    ld a,(_line_n)
    ld ixl,a
    ld a,(_line_y)
    ld d,0x4B
    cp a,64
    jr c,lines_half
    ld d,0x8B
    sub a,64
lines_half:
    ld ixh,a
    ld a,d
    ld bc,0x123B
    out (c),a
    ld a,(_line_part)
    ex af,af'
    ld hl,(_line_from)
    ld bc,(_line_less)
    ld de,(_line_more)
lines_next:
    push hl
    exx
    pop hl
    ld d,ixh
lines_x:
    ld e,0
    ld a,0xE3
    call _code
    exx
    ex af,af'
lines_step:
    add a,0
    jr c,lines_more
    ex af,af'
    or a,a
    sbc hl,bc
    dec ixh
    jp m,lines_cross
    dec ixl
    jr nz,lines_next
    jr lines_end
lines_more:
    ex af,af'
    or a,a
    sbc hl,de
    dec ixh
    jp m,lines_cross
    dec ixl
    jr nz,lines_next
lines_end:
    pop ix
    ret
lines_cross:
    ; on to the upper half of the playfield
    push bc
    ld bc,0x123B
    ld a,0x4B
    out (c),a
    pop bc
    ld ixh,63
    dec ixl
    jr nz,lines_next
    pop ix
    ret
__endasm;
}

/*
static void lines(void)
{
    uint8_t y = line_y, n = line_n, x;
    uint16_t from = line_from, part = line_part, sum = code_at;
    uint8_t p;

    do {
        for (x = 0; x < code_n; ++x) {
            p = *(uint8_t *)(from + (pixel x of the row));
            if (p != PIC_TRANSPARENT)
                playfield[y][(uint8_t)(line_x + x)] = p;
        }
        part += line_step;
        from -= part > 255 ? line_more : line_less;
        part &= 255;
        --y;
    } while (--n);
}
*/

/* The setup of a picture: which rows and columns are in view, the steps
 * through the picture, and the code for its rows when the last picture had
 * other columns. */
static uint8_t last_w, last_to, last_skip, last_n, last_flip;

void sprite(const picture_t *im) __naked __z88dk_fastcall
{
    (void)im;
__asm
    push ix
    push hl
    pop ix                      ; ix = the picture: page, at, at, w, h
    ld a,(_spr_h)
    or a,a
    jp z,sprite_end
    ld a,(_spr_w)
    or a,a
    jp z,sprite_end

    ; the bottom row in view: the least of spr_bottom, spr_clip and 128
    ld hl,(_spr_bottom)
    ld de,(_spr_clip)
    ld a,l
    sub a,e
    ld a,h
    sbc a,d
    jp po,sprite_v1
    xor a,0x80
sprite_v1:
    jp m,sprite_low             ; bottom < clip
    ex de,hl
sprite_low:
    bit 7,h
    jp nz,sprite_end
    ld a,h
    or a,a
    jr nz,sprite_128
    ld a,l
    or a,a
    jp z,sprite_end
    cp a,129
    jr c,sprite_y
sprite_128:
    ld a,128
sprite_y:
    ; a = y, one row under the first row drawn
    ld c,a
    dec a
    ld (_line_y),a
    ld hl,(_spr_bottom)
    ld b,0
    or a,a
    sbc hl,bc                   ; hl = rows that are not in view
    ld a,h
    or a,a
    jp nz,sprite_end
    ld a,(_spr_h)
    sub a,l
    jp c,sprite_end
    jp z,sprite_end
    cp a,c
    jr c,sprite_rows
    ld a,c                      ; no more rows than there are above
sprite_rows:
    ld (_line_n),a
    ld a,l
    ex af,af'                   ; the rows not in view

    ; the step through the rows
    ld a,(_spr_h)
    ld b,(ix+4)
    call sprite_step            ; hl = step
    ex af,af'
    call sprite_first           ; de = the first one
    ld a,e
    ld (_line_part),a
    ld a,l
    ld (_line_step),a
    ld b,d                      ; b = its row, from the bottom
    ld d,h
    ld e,(ix+3)
    mul d,e
    ld l,(ix+3)
    ld h,0
    add hl,de                   ; de = less, hl = more
    ld a,(_spr_flip)
    bit 1,a
    jr z,sprite_upright
    xor a,a
    sub a,e
    ld e,a
    sbc a,a
    sub a,d
    ld d,a
    xor a,a
    sub a,l
    ld l,a
    sbc a,a
    sub a,h
    ld h,a
    ld a,b
    jr sprite_row
sprite_upright:
    ld a,(ix+4)
    dec a
    sub a,b
sprite_row:
    ld (_line_less),de
    ld (_line_more),hl
    ld d,a
    ld e,(ix+3)
    mul d,e
    ld l,(ix+1)
    ld h,(ix+2)
    add hl,de
    ld de,0x4000
    add hl,de
    push hl                     ; the row in the picture

    ; the columns in view
    ld hl,(_spr_x)
    ld a,h
    or a,a
    jr z,sprite_inside
    inc a
    jr nz,sprite_none
    ; it starts left of the playfield
    sub a,l
    jr z,sprite_none
    ld c,a                      ; c = columns not in view
    xor a,a
    ld (_line_x),a
    ld a,(_spr_w)
    sub a,c
    jr c,sprite_none
    jr z,sprite_none
    ld b,a
    jr sprite_columns
sprite_none:
    pop hl
    jp sprite_end
sprite_inside:
    ld a,l
    ld (_line_x),a
    ld c,0
    cpl
    ld b,a                      ; b = room, less 1
    ld a,(_spr_w)
    dec a
    cp a,b
    jr nc,sprite_cut
    ld b,a
sprite_cut:
    inc b
sprite_columns:
    ; b = columns to draw, c = columns not in view
    ld hl,_last_w
    ld a,(ix+3)
    cp a,(hl)
    jr nz,sprite_new
    inc hl
    ld a,(_spr_w)
    cp a,(hl)
    jr nz,sprite_new
    inc hl
    ld a,c
    cp a,(hl)
    jr nz,sprite_new
    inc hl
    ld a,b
    cp a,(hl)
    jr nz,sprite_new
    inc hl
    ld a,(_spr_flip)
    cp a,(hl)
    jr z,sprite_same
sprite_new:
    ld hl,_last_w
    ld a,(ix+3)
    ld (hl),a
    inc hl
    ld a,(_spr_w)
    ld (hl),a
    inc hl
    ld (hl),c
    inc hl
    ld (hl),b
    inc hl
    ld a,(_spr_flip)
    ld (hl),a
    and a,1
    ld (_code_back),a
    ld a,b
    ld (_code_n),a
    ld a,c
    ex af,af'
    ld a,(_spr_w)
    ld b,(ix+3)
    call sprite_step
    ld (_code_step),hl
    ex af,af'
    call sprite_first
    ld (_code_at),de
    call _columns
sprite_same:
    pop hl
    ld a,(_code_at+1)
    ld e,a
    ld a,(_code_back)
    or a,a
    ld a,e
    jr z,sprite_from
    ld a,(ix+3)
    dec a
    sub a,e
sprite_from:
    add hl,a
    ld (_line_from),hl
    ld a,(ix+0)
    nextreg 0x52,a
    call _lines
sprite_end:
    pop ix
    ret

    ; hl = 256 * b / a, for a size of b drawn as a: also ratio()
sprite_step:
    ld hl,0x0100
    cp a,b
    ret z
    ld hl,_recip
    ld e,a
    ld d,0
    add hl,de
    add hl,de
    ld e,(hl)
    inc hl
    ld h,(hl)
    ld d,b
    mul d,e
    ld l,d
    ld d,h
    ld e,b
    mul d,e
    ld h,0
    add hl,de
    ret

    ; de = hl / 2 + hl * a
sprite_first:
    ld b,a
    ld d,h
    ld e,b
    mul d,e
    ld c,e
    ld d,l
    ld e,b
    mul d,e
    ld a,d
    add a,c
    ld d,a
    push hl
    srl h
    rr l
    add hl,de
    ex de,hl
    pop hl
    ret
__endasm;
}

uint16_t ratio(uint8_t a, uint8_t b) __naked __preserves_regs(iyl,iyh) __z88dk_callee
{
    (void)a;
    (void)b;
__asm
    pop hl
    pop de                      ; e = a, d = b
    push hl
    ld a,e
    ld b,d
    jp sprite_step
__endasm;
}

/*
uint16_t ratio(uint8_t a, uint8_t b)
{
    return a == b ? 256 : (uint16_t)(((uint32_t)recip[a] * b) >> 8);
}

void sprite(const picture_t *im)
{
    int16_t y, n;
    uint16_t step, at;
    uint8_t skip, r, room, cols, w = spr_w, h = spr_h;

    if (!w || !h)
        return;

    // the rows in view
    y = spr_bottom;
    if (y > spr_clip)
        y = spr_clip;
    if (y > 128)
        y = 128;
    skip = (uint8_t)(spr_bottom - y);
    if (skip >= h)
        return;
    n = h - skip;
    if (n > y)
        n = y;
    if (n <= 0)
        return;
    line_n = (uint8_t)n;
    line_y = (uint8_t)(y - 1);

    step = h == im->h ? 256 : (uint16_t)(((uint32_t)recip[h] * im->h) >> 8);
    at = (step >> 1) + step * skip;
    line_part = (uint8_t)at;
    line_step = (uint8_t)step;
    r = (uint8_t)(at >> 8);
    line_less = (step >> 8) * im->w;
    line_more = line_less + im->w;
    if (spr_flip & 2) {
        line_less = -line_less;
        line_more = -line_more;
    } else {
        r = im->h - 1 - r;
    }
    line_from = WIN_A + im->at + (uint16_t)r * im->w;

    // the columns in view
    skip = 0;
    if (spr_x < 0) {
        if (spr_x <= -(int16_t)w)
            return;
        skip = (uint8_t)-spr_x;
        line_x = 0;
    } else {
        if (spr_x > 255)
            return;
        line_x = (uint8_t)spr_x;
    }
    cols = w - skip;
    room = 255 - line_x;
    if ((uint8_t)(cols - 1) > room)
        cols = room + 1;

    if (w != last_to || im->w != last_w || skip != last_skip || cols != last_n || spr_flip != last_flip) {
        last_to = w;
        last_w = im->w;
        last_skip = skip;
        last_n = cols;
        last_flip = spr_flip;
        code_step = w == im->w ? 256 : (uint16_t)(((uint32_t)recip[w] * im->w) >> 8);
        code_at = (code_step >> 1) + code_step * skip;
        code_n = cols;
        code_back = spr_flip & 1;
        columns();
    }
    r = (uint8_t)(code_at >> 8);
    line_from += code_back ? (uint8_t)(im->w - 1 - r) : r;

    ZXN_WRITE_MMU2(im->page);
    lines();
}
*/

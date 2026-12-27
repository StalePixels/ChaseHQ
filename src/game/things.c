/* The sprites of a picture.
 *
 * thing_put gives each tile of an image that is in view one of the 128 sprites,
 * what is nearest first: sprite 0 is on top. Pattern RAM holds 128 tiles of 4
 * bits, or half as many of 8. It works as a cache: a tile stays there while
 * pictures use it, and things_end finds places for the tiles that are not there
 * yet, and lists them. sprites_send copies those tiles and the attributes to
 * the sprite hardware, while the beam is not in the playfield.
 *
 * A thing behind the top of a hill is cut there. The tile across the cut is
 * copied for that picture alone, with the rows under the cut clear. */
#include <stdint.h>
#include <string.h>
#include <arch/zxn.h>

#include "game/game.h"
#include "game/view.h"

#define ATTRIBUTES    5
#define HIDDEN        0x40          /* attribute 3 of a sprite that does not show.
                                       Without bit 6 the sprite has four bytes, and
                                       the fifth goes to the next sprite */
#define SLOTS         128

int16_t thing_x, thing_y;
uint8_t thing_clip, thing_flip;

uint8_t attributes[SPRITES * ATTRIBUTES + ATTRIBUTES];
static uint8_t *attribute_at;
uint8_t sprite_n;
static uint8_t sprite_last;   /* in this picture and the last one */

static uint8_t picture;                 /* counts them; never 0 */

/* Three tables of a byte for each slot, from a multiple of 256: the picture
 * that last used it, and the address of the tile in it, a tile_t at WIN_B, low
 * bytes at 256 and high bytes at 512. */
static uint8_t slot_room[2 * 256 + SLOTS + 255];
static uint8_t *slots;

/* Tiles that need a place. */
typedef struct {
    uint16_t tile;
    uint16_t attribute;                 /* its sprite's bytes */
    uint8_t rows;                       /* 16, or fewer when it is cut */
    uint8_t wide;
} need_t;
#define needs         ((need_t *)need_room) /* in main memory */
typedef char need_fit[sizeof(need_t) == NEED_BYTES ? 1 : -1];
static need_t *need_at;

/* Tiles to copy: the bytes that send() reads. */
typedef struct {
    uint8_t select;                     /* for port 0x303B */
    uint8_t page;
    uint16_t from;                      /* at WIN_A */
    uint8_t bytes;                      /* 0 is 256 */
    uint8_t clear;                      /* 8 or 16 for each row under the cut */
    uint8_t fill;                       /* a byte of clear pixels */
} send_t;
#define sends         ((send_t *)send_room) /* in main memory */
typedef char send_fit[sizeof(send_t) == SEND_BYTES ? 1 : -1];
static uint8_t send_n;

static uint8_t put_palette, put_wide;   /* thing_put sets both at once */

static void put_image(const image_t *im) __naked __z88dk_fastcall __preserves_regs(iyl,iyh)
{
    (void)im;
__asm
    ld b,(hl)                   ; b = tiles
    inc hl
    ld a,(hl)
    ld (put_w),a
    inc hl
    ld a,(hl)
    ld (put_h),a
    inc hl
    ld a,b
    or a,a
    ret z
    ld (put_n),a
    ; none of it is in view when x is over 255 or x + w is under 1
    ld de,(_thing_x)
    ld a,d
    or a,a
    jr z,put_near
    ret p
    ld a,(put_w)
    add a,e
    ret nc
    ret z
    inc d
    ret nz
put_near:
    ; Is all of it in view, and right way up? Then its tiles need no tests.
    ld a,(_sprite_n)
    add a,b
    jp c,put_slow
    cp a,129
    jp nc,put_slow
    ld a,(_thing_flip)
    and a,4                     ; FLIP_OVER
    jp nz,put_slow
    ld de,(_thing_y)
    ld a,d
    or a,a
    jp nz,put_slow
    ld a,(_thing_clip)
    cp a,e
    jp c,put_slow
    ld a,(put_h)
    dec a
    cp a,e
    jp nc,put_slow
    ld a,e
    add a,80
    ld (fast_y+1),a
    ld de,(_thing_x)
    ld a,d
    or a,a
    jp nz,put_slow
    ld a,(put_w)
    dec a
    add a,e
    jp c,put_slow
    ; attribute 2, without bit 8 of x
    ld a,(_put_palette)
    ld c,a
    ld a,(_thing_flip)
    or a,c
    ld (fast_flags+1),a
    ld a,(_put_wide)
    ld (fast_wide+1),a
    ; sprite x is x + 32 and more, or x + w + 16 and less when mirrored
    ld a,(_thing_flip)
    and a,8                     ; FLIP_SIDEWAYS
    ld a,32
    ld bc,0x80CE                ; ADD A,B and ADC A,n
    jr z,fast_x_set
    ld a,(put_w)
    add a,16
    ld bc,0x90DE                ; SUB A,B and SBC A,n
fast_x_set:
    push hl
    ld h,0
    ld l,a
    add hl,de
    ld a,l
    ld (fast_x+1),a
    ld a,h
    ld (fast_x_high+1),a
    pop hl
    ld a,b
    ld (fast_x_way),a
    ld a,c
    ld (fast_x_carry),a
    ld a,(put_n)
    ld b,a
    ld a,(_sprite_n)
    add a,b
    ld (_sprite_n),a
    ld de,(_attribute_at)
    ; hl = tile, de = attributes, b = tiles
fast_next:
    push bc
    ld a,(hl)
    ld c,a
    and a,15
    swapnib
    ld b,a
fast_x:
    ld a,0
fast_x_way:
    add a,b
    ld (de),a
fast_x_high:
    ld a,0
fast_x_carry:
    adc a,0
fast_flags:
    or a,0
    ld b,a
    inc de
    ld a,c
    and a,0xF0
    neg
fast_y:
    add a,0
    ld (de),a
    inc de
    ld a,b
    ld (de),a
    inc de
    inc hl
    inc hl
    inc hl
    ld a,(hl)
    cp a,0xFF
    jr z,fast_need
    ld c,a
fast_slots:
    ld b,0
fast_picture:
    ld a,0
    ld (bc),a
fast_wide:
    ld a,0
    or a,a
    jr nz,fast_two
    ld a,c
    scf
    rra
    set 6,a
    ld (de),a
    inc de
    ld a,2
    rra
    rrca
    ld (de),a
fast_more:
    inc de
    inc hl
    pop bc
    dec b
    jp nz,fast_next
    ld (_attribute_at),de
    ret
fast_two:
    ld a,(bc)
    inc c
    ld (bc),a
    ld a,c
    srl a
    or a,0xC0
    ld (de),a
    inc de
    xor a,a
    ld (de),a
    jr fast_more

fast_need:
    ; it is not in pattern RAM: hl = its slot, de = attribute 3
    push hl
    push de
    dec hl
    dec hl
    dec hl
    ld b,h
    ld c,l
    ld hl,(_need_at)
    ld (hl),c
    inc hl
    ld (hl),b
    inc hl
    ld (hl),e
    inc hl
    ld (hl),d
    inc hl
    ld (hl),16
    inc hl
    ld a,(fast_wide+1)
    ld (hl),a
    inc hl
    ld (_need_at),hl
    pop de
    pop hl
    inc de
    jr fast_more

put_slow:
    push ix
put_next:
    ld a,(_sprite_n)
    cp a,128
    jp nc,put_end
    push bc
    ld c,(hl)                   ; c = place
    ; its left edge
    ld a,c
    and a,15
    swapnib
    ld e,a                      ; e = pixels from the left
    ld d,0
    ld a,(_thing_flip)
    and a,8                     ; FLIP_SIDEWAYS
    jr z,put_across
    ld a,(put_w)
    sub a,16
    sbc a,a
    ld d,a
    ld a,(put_w)
    sub a,16
    sub a,e
    ld e,a
    jr nc,put_across_flip
    dec d
put_across_flip:
put_across:
    push hl
    ld hl,(_thing_x)
    add hl,de
    ld a,h
    or a,a
    jr z,put_x
    inc a
    jp nz,put_out
    ld a,l
    cp a,0xF1
    jp c,put_out
put_x:
    ld de,32
    add hl,de
    ex de,hl                    ; de = sprite x
    ; the row under it
    ld a,c
    and a,0xF0
    ld c,a
    ld a,(_thing_flip)
    and a,4                     ; FLIP_OVER
    jr z,put_up
    ld a,(put_h)
    sub a,16
    sub a,c
    ld c,a
    jr nc,put_up
    ld b,0xFF
    jr put_up_flip
put_up:
    ld b,0
put_up_flip:
    ld hl,(_thing_y)
    or a,a
    sbc hl,bc
    bit 7,h
    jp nz,put_out
    ld a,h
    or a,a
    jp nz,put_out
    or a,l
    jp z,put_out
    ; l = the row under it, 1 to 255; is some of it behind a hill?
    ld a,(_thing_clip)
    ld c,16
    sub a,l
    jr nc,put_whole
    add a,16
    jp z,put_out
    jp nc,put_out
    ld c,a                      ; c = rows in view
put_whole:
    ld a,l
    add a,80                    ; the sprite y of its top row
    ld b,a                      ; b = y, c = rows, de = x
    pop hl
    ; the attributes
    push hl
    ld hl,(_attribute_at)
    ld (hl),e
    inc hl
    ld (hl),b
    inc hl
    ld a,(_put_palette)
    or a,d
    ld b,a
    ld a,(_thing_flip)
    or a,b
    ld (hl),a
    inc hl
    ex de,hl                    ; de = attribute 3
    pop hl
    ld a,c
    cp a,16
    jp nz,put_need              ; a cut tile is made each time
    push hl
    inc hl
    inc hl
    inc hl
    ld a,(hl)
    pop hl
    cp a,0xFF
    jp z,put_need
    ; it is in pattern RAM
    push hl
    ld c,a
    ld hl,(_slots)
    ld l,a
    ld a,(_picture)
    ld (hl),a
    ld a,(_put_wide)
    or a,a
    jr z,put_there
    inc hl
    ld a,(_picture)
    ld (hl),a
put_there:
    ex de,hl
    ld a,c
    srl a
    ld b,a
    set 7,a
    set 6,a
    ld (hl),a
    inc hl
    ld a,(_put_wide)
    or a,a
    ld a,0
    jr nz,put_wide_one
    ld a,c
    rrca
    rrca
    and a,0x40                  ; the odd half of a pattern
    or a,0x80
put_wide_one:
    ld (hl),a
    inc hl
    ld (_attribute_at),hl
    pop hl
put_done:
    ld a,(_sprite_n)
    inc a
    ld (_sprite_n),a
put_skip:
    ld de,4
    add hl,de
    pop bc
    dec b
    jp nz,put_next
put_end:
    pop ix
    ret
put_out:
    pop hl
    jr put_skip

put_need:
    ; hl = tile, de = attribute 3, c = rows
    push hl
    ex de,hl                    ; de = tile, hl = attribute
    push hl
    inc hl
    inc hl
    ld (_attribute_at),hl
    ld hl,(_need_at)
    ld (hl),e
    inc hl
    ld (hl),d
    inc hl
    pop de
    ld (hl),e
    inc hl
    ld (hl),d
    inc hl
    ld (hl),c
    inc hl
    ld a,(_put_wide)
    ld (hl),a
    inc hl
    ld (_need_at),hl
    pop hl
    jp put_done
put_n:
    defb 0
put_w:
    defb 0
put_h:
    defb 0
__endasm;
}

/*
static void put_image(const image_t *im)
{
    const tile_t *t = (const tile_t *)(im + 1);
    uint8_t n;
    int16_t x, y;

    for (n = im->n; n && sprite_n < SPRITES; --n, ++t) {
        x = (t->place & 15) * 16;
        x = thing_x + (thing_flip & FLIP_SIDEWAYS ? im->w - 16 - x : x);
        y = t->place & 0xF0;
        y = thing_y - (thing_flip & FLIP_OVER ? im->h - 16 - y : y);
        if (x < -15 || x > 255 || y < 1 || y > 255 || y - 16 >= thing_clip)
            continue;
        attribute_at[0] = x + 32;
        attribute_at[1] = y + 80;
        attribute_at[2] = put_palette | thing_flip | ((x + 32) >> 8);
        if (y <= thing_clip && t->slot != NO_SLOT) {
            used[t->slot] = picture;                    // and the next one, when it is wide
            attribute_at[3] = 0xC0 | (t->slot >> 1);
            attribute_at[4] = put_wide ? 0 : 0x80 | ((t->slot & 1) << 6);
        } else {
            need_at->tile = t;
            need_at->attribute = &attribute_at[3];
            need_at->rows = y <= thing_clip ? 16 : 16 - (y - thing_clip);
            need_at->wide = put_wide;
            ++need_at;
        }
        attribute_at += ATTRIBUTES;
        ++sprite_n;
    }
}
*/

/* Attribute 4 gets its other bits in places_find, so these wait until then. */
#define WIDER         32
typedef struct {
    uint8_t *attribute;
    uint8_t by;
} wider_t;
static wider_t wider[WIDER];
static uint8_t wider_n;

/* What put_image has in its code for all of a picture. */
static void put_ready(void) __naked __preserves_regs(d,e,iyl,iyh)
{
__asm
    ld a,(_picture)
    ld (fast_picture+1),a
    ld a,(_slots+1)
    ld (fast_slots+1),a
    ret
__endasm;
}

void things_begin(void)
{
    if (!++picture)
        ++picture;
    attribute_at = attributes;
    need_at = needs;
    put_ready();
    sprite_n = wider_n = 0;
    ZXN_WRITE_MMU2(PAGE_TABLES);
    ZXN_WRITE_MMU3(PAGE_IMAGES);
}

/* What thing_put needs of a thing, in 8 bytes. things_ready copies it here
 * from the tables of the stage. */
typedef struct {
    uint16_t images;                    /* of tables_t.images, at WIN_A */
    uint8_t palette;
    uint8_t wide;
    uint8_t first;
    uint8_t n;
    uint8_t half;                       /* an image serves two sizes */
    uint8_t spare;
} quick_t;
static quick_t quick[THINGS];

/* The same for the objects beside the road, by side * 16 + id, and how far
 * each is from the edge of the road at each size. */
static uint8_t beside_thing[32], beside_flip[32];
static int8_t beside_x[32][SIZES_MAX];

/* Puts a thing at a size, or at its largest one when `size` is larger. */
void thing_put(uint8_t thing, uint8_t size) __naked __preserves_regs(iyl,iyh) __z88dk_callee
{
    (void)thing;
    (void)size;
__asm
    pop hl
    pop de                      ; e = thing, d = size
    push hl
thing_put_in:
    ld a,d
    ld d,8
    mul d,e
    ld hl,_quick
    add hl,de
    ld e,(hl)
    inc hl
    ld d,(hl)
    inc hl
    ld c,(hl)
    inc hl
    ld b,(hl)
    inc hl
    sub a,(hl)
    inc hl
    jr nc,thing_put_size
    xor a,a
thing_put_size:
    ld (_put_palette),bc        ; and put_wide after it
    ld b,(hl)
    inc hl
    bit 0,(hl)
    jr z,thing_put_each
    srl a
thing_put_each:
    cp a,b
    ret nc
    ex de,hl
    add a,a
    add hl,a
    ld e,(hl)
    inc hl
    ld d,(hl)
    ex de,hl
    jp _put_image
__endasm;
}

/*
void thing_put(uint8_t thing, uint8_t size)
{
    const quick_t *q = &quick[thing];

    size = size < q->first ? 0 : size - q->first;
    if (q->half)
        size >>= 1;
    if (size >= q->n)
        return;
    put_wide = q->wide;
    put_palette = q->palette;
    put_image((const image_t *)((const uint16_t *)q->images)[size]);
}
*/

/* The objects beside segment d of a road with four lanes, on both sides. i is
 * the segment's entry in the ring. */
const int16_t *beside_rights, *beside_lefts;
uint8_t beside_up;

void beside_put(uint8_t d, uint8_t i) __naked __preserves_regs(iyl,iyh) __z88dk_callee
{
    (void)d;
    (void)i;
__asm
    pop hl
    pop de                      ; e = d, d = i
    push hl
    ld a,e
    add a,a
    ld (beside_d),a
    ld a,d
    ld (beside_i),a
    ; its size
    ld a,(beside_d)
    ld hl,_proj_s
    add hl,a
    ld a,(hl)
    inc hl
    ld h,(hl)
    add a,a
    ld a,h
    adc a,a
    ld hl,0x4000+5890           ; TA->size_of
    add hl,a
    ld a,(hl)
    ld (beside_size),a
    ld a,(beside_d)
    ld hl,_proj_y
    add hl,a
    ld e,(hl)
    inc hl
    ld d,(hl)
    ld a,(_beside_up)
    or a,a
    jr z,beside_level
    ld l,a
    ld h,0
    ex de,hl
    sbc hl,de
    ex de,hl
beside_level:
    ld (_thing_y),de
    ; the right one
    ld a,(beside_i)
    ld hl,_ring_right
    add hl,a
    ld a,(hl)
    or a,a
    jr z,beside_left
    push af
    ld a,(beside_d)
    ld hl,(_beside_rights)
    add hl,a
    ld e,(hl)
    inc hl
    ld d,(hl)
    pop af
    call beside_one
beside_left:
    ld a,(beside_i)
    ld hl,_ring_left
    add hl,a
    ld a,(hl)
    or a,a
    ret z
    or a,16
    push af
    ld hl,(_beside_lefts)
    ld a,h
    or a,a
    jr z,beside_whole
    ld a,(beside_d)
    add hl,a
    ld e,(hl)
    inc hl
    ld d,(hl)
    pop af
    jr beside_one
beside_whole:
    ld a,(beside_d)
    ld hl,_proj_w
    add hl,a
    ld c,(hl)
    inc hl
    ld b,(hl)
    ld hl,_proj_x
    add hl,a
    ld a,(hl)
    inc hl
    ld h,(hl)
    ld l,a
    or a,a
    sbc hl,bc
    ex de,hl
    pop af
    ; a = side * 16 + id, de = the edge in 1/16 pixels
beside_one:
    ld c,a
    ld hl,8
    add hl,de
    sra h
    rr l
    sra h
    rr l
    sra h
    rr l
    sra h
    rr l
    push hl
    ld b,0
    ld hl,_beside_flip
    add hl,bc
    ld a,(hl)
    ld (_thing_flip),a
    ld hl,_beside_thing
    add hl,bc
    ld a,(hl)
    or a,a
    jr z,beside_none
    ld b,a                      ; b = thing
    ld e,c
    ld d,34                     ; SIZES_MAX
    mul d,e
    ld hl,_beside_x
    add hl,de
    ld a,(beside_size)
    ld c,a
    add hl,a
    ld a,(hl)
    pop hl
    ld e,a
    add a,a
    sbc a,a
    ld d,a
    add hl,de
    ld (_thing_x),hl
    ld e,b
    ld d,c
    jp thing_put_in
beside_none:
    pop hl
    ret
beside_d:
    defb 0
beside_i:
    defb 0
beside_size:
    defb 0
__endasm;
}

/*
void beside_put(uint8_t d, uint8_t i)
{
    uint8_t size = SIZE_AT(proj_s[d]), id;

    thing_y = proj_y[d] - beside_up;
    if (ring_right[i]) {
        id = ring_right[i];
        thing_x = ((beside_rights[d] + 8) >> 4) + beside_x[id][size];
        thing_flip = beside_flip[id];
        thing_put(beside_thing[id], size);
    }
    (the same for ring_left, id + 16 and beside_lefts[d], or
     proj_x[d] - proj_w[d] when beside_lefts is 0)
}
*/

/* One object beside the road, at x. */

uint8_t beams;
static int8_t beam_left[SIZES_MAX], beam_right[SIZES_MAX]; /* by size, from the
                                           roadsides */

/* The backdrop with its foot on row thing_y, moved x pixels to the left: each of
 * its tiles, again every 80 pixels. Returns 0, and does nothing, when a tile is
 * not in pattern RAM. */
static const image_t *back_image;

uint8_t backdrop_put(uint8_t x) __naked __z88dk_fastcall __preserves_regs(iyl,iyh)
{
    (void)x;
__asm
    ld a,l
    ld (back_left+1),a
    ld hl,(_back_image)
    ld b,(hl)
    inc hl
    inc hl
    inc hl                      ; hl = the first tile, b = how many
    push hl
    push bc
    inc hl
    inc hl
    inc hl
back_look:
    ld a,(hl)
    inc a
    jp z,back_not
    add hl,4
    djnz back_look
    pop bc
    pop hl
    ld a,(_thing_y)
    add a,80
    ld (back_foot+1),a
    ld de,(_attribute_at)
back_tile:
    push bc
    ld a,(hl)
    and a,15
    swapnib
back_left:
    sub a,0
    add a,32                    ; the sprite x of the first one in view
    jp m,back_on
    cp a,17
    jr nc,back_in
back_on:
    add a,80
back_in:
    ld c,a
    ld a,(hl)
    and a,0xF0
    neg
back_foot:
    add a,0
    ld b,a                      ; b = y
    inc hl
    inc hl
    inc hl
    ld a,(hl)
    inc hl
    push hl
    ld hl,(_slots)
    ld l,a
    ld a,(_picture)
    ld (hl),a
    ld a,(_quick+THING_BACKDROP*8+3)
    or a,a
    jr nz,back_wide
    ld a,l
    scf
    rra
    set 6,a
    ld h,a                      ; h, l = attributes 3 and 4
    ld a,2
    rra
    rrca
    ld l,a
    jr back_sprites
back_wide:
    ; the next half of the pattern too
    ld a,(hl)
    inc l
    ld (hl),a
    ld a,l
    srl a
    or a,0xC0
    ld h,a
    ld l,0
back_sprites:
    ld a,(_quick+THING_BACKDROP*8+2)
    ld (back_flags+1),a
back_copy:
    ld a,c
    ld (de),a
    inc de
    ld a,b
    ld (de),a
    inc de
back_flags:
    ld a,0
    ld (de),a
    inc de
    ld a,h
    ld (de),a
    inc de
    ld a,l
    ld (de),a
    inc de
    ld a,(_sprite_n)
    inc a
    ld (_sprite_n),a
    ld a,(back_flags+1)
    bit 0,a
    jr nz,back_done             ; that was the one over 255
    ld a,c
    add a,80
    ld c,a
    jr nc,back_copy
    cp a,32                     ; under 288 it still shows
    jr nc,back_done
    ld a,(back_flags+1)
    inc a
    ld (back_flags+1),a
    jr back_copy
back_done:
    pop hl
    pop bc
    dec b
    jp nz,back_tile
    ld (_attribute_at),de
    ld l,1
    ret
back_not:
    pop bc
    pop hl
    ld l,0
    ret
__endasm;
}

/*
uint8_t backdrop_put(uint8_t x)
{
    const tile_t *t = (const tile_t *)(back_image + 1);
    uint8_t n;
    int16_t at;

    if (any t[n].slot == NO_SLOT)
        return 0;
    for (n = back_image->n; n; --n, ++t) {
        for (at = (t->place & 15) * 16 - x; at < 256; at += 80) {
            if (at > -16)
                (a sprite of t at `at`, with its foot (t->place >> 4) * 16 over thing_y)
        }
    }
    return 1;
}
*/

/* Copies what a picture needs from the tables. */
static void things_ready(void)
{
    const thing_t *t;
    const object_t *o;
    quick_t *q;
    uint8_t i, side, k, half;
    int16_t x;
    const image_t *im;

    ZXN_WRITE_MMU2(PAGE_TABLES);
    ZXN_WRITE_MMU3(PAGE_IMAGES);
    for (i = 0, t = TA->things, q = quick; i < THINGS; ++i, ++t, ++q) {
        q->images = (uint16_t)(TA->images + t->image);
        q->palette = t->palette;
        q->wide = t->wide & 1;
        q->half = t->wide >> 1;
        q->first = t->first;
        q->n = t->n;
    }
    beams = quick[THING_BEAM].n;
    back_image = (const image_t *)TA->images[TA->things[THING_BACKDROP].image];
    for (side = 0; side < 2; ++side) {
        for (i = 0; i < OBJECTS; ++i) {
            o = &TA->objects[side][i];
            k = (uint8_t)(side << 4) + i;
            beside_thing[k] = i ? o->thing : 0;
            if (!beside_thing[k])
                continue;
            beside_flip[k] = o->flip;
            t = &TA->things[o->thing];
            half = t->wide >> 1;
            for (k = 0; k < SIZES_MAX && k >> half < t->n; ++k) {
                /* the images have the widths of the sizes */
                im = (const image_t *)TA->images[t->image + (k >> half)];
                x = im->w;
                x = (int16_t)(o->x * x) / (int16_t)o->w;
                beside_x[(uint8_t)(side << 4) + i][k] = x < -128 ? -128 : (int8_t)x;
                if (i == SUPPORT)
                    (side ? beam_left : beam_right)[k] = (int8_t)x + (im->w >> 1);
            }
        }
    }
}

/* Gives each tile in needs[] a place, and fills in its sprite and sends[]. A
 * slot is free when this picture does not use it. The search for places goes up
 * for 8-bit tiles, which take two, and down for 4-bit ones. */
static uint8_t places_up;

static void places_find(void) __naked __preserves_regs(iyl,iyh)
{
__asm
    push ix
    push iy
    xor a,a
    ld (_send_n),a
    ld (_places_up),a
    ld a,(_picture)
    ld (places_picture+1),a
    ld ix,_send_room
    ; hl2 goes down through the slots, b2 is the picture
    ld hl,(_slots)
    ld l,128
    push hl
    exx
    pop hl
    ld a,(_picture)
    ld b,a
    exx
    ld hl,_need_room
places_next:
    ld de,(_need_at)
    ld a,l
    cp a,e
    jr nz,places_one
    ld a,h
    cp a,d
    jp z,places_end
places_one:
    ; needs[]: tile, attribute, rows, wide
    ld a,(hl)
    ld iyl,a
    inc hl
    ld a,(hl)
    ld iyh,a                    ; iy = tile
    inc hl
    ld e,(hl)
    inc hl
    ld d,(hl)                   ; de = attribute 3
    inc hl
    ld b,(hl)                   ; b = rows
    inc hl
    ld a,(hl)
    inc hl
    push hl                     ; the next one of needs[]
    ld c,a
    ld a,b
    cp a,16
    jr nz,places_new
    ld a,(iy+3)
    inc a
    jr z,places_new
    ; an earlier one of needs[] is the same tile: it has a place now
    dec a
    ld b,a
    ex de,hl
    srl a
    or a,0xC0
    ld (hl),a
    inc hl
    ld a,c
    or a,a
    ld a,0
    jr nz,places_same
    ld a,b
    rrca
    rrca
    and a,0x40
    or a,0x80
places_same:
    ld (hl),a
    pop hl
    jp places_next
places_new:
    ld a,c
    or a,a
    jp nz,places_wide

    ; 4 bits: the next free slot down
    exx
    ld a,b
places_down:
    dec l
    bit 7,l
    jr nz,places_down_none
    cp a,(hl)
    jr z,places_down
    ld (hl),a
    ld a,l
    exx
    ld c,a                      ; c = slot
    ld hl,(_slots)
    ld l,a
    inc h
    call places_take
    ; the sprite
    ex de,hl
    ld a,c
    srl a
    or a,0xC0
    ld (hl),a
    inc hl
    ld a,c
    rrca
    rrca
    and a,0x40
    or a,0x80
    ld (hl),a
    ; what to copy: 8 bytes for each row
    ld a,b
    add a,a
    add a,a
    add a,a
    ld (ix+4),a
    neg
    add a,128
    ld (ix+5),a
    ld (ix+6),0x33
    ld a,c
    srl a
    jr nc,places_send
    or a,0x80
places_send:
    ld (ix+0),a
    ld a,(iy+1)
    ld (ix+1),a
    ld d,(iy+2)
    ld e,128
    mul d,e
    ld (ix+2),e
    ld a,d
    add a,0x40                  ; WIN_A
    ld (ix+3),a
    ld de,7
    add ix,de
    ld hl,_send_n
    inc (hl)
    pop hl
    jp places_next

places_down_none:
    ld l,0                      ; and none for the next one
    exx
places_none:
    ; no room: the sprite does not show, and still has a fifth byte (bit 6)
    ld a,0x40
    ld (de),a
    inc de
    xor a,a
    ld (de),a
    pop hl
    jp places_next

    ; 8 bits: the next two free slots up
places_wide:
    ld hl,(_slots)
    ld a,(_places_up)
places_wide_next:
    cp a,127
    jr nc,places_none
    ld l,a
places_picture:
    ld a,0
    cp a,(hl)
    jr z,places_wide_more
    inc l
    cp a,(hl)
    jr z,places_wide_more       ; DEC changes the flag, so it comes later
    dec l
    jr places_wide_have
places_wide_more:
    ld a,l
    and a,0xFE
    add a,2
    jr places_wide_next
places_wide_have:
    ld (hl),a
    inc l
    ld (hl),a
    ld c,l                      ; the second one
    inc h
    call places_take
    dec c
    ld hl,(_slots)
    ld l,c
    inc h
    call places_take
    ld a,c
    add a,2
    ld (_places_up),a
    ex de,hl
    ld a,c
    srl a
    ld (ix+0),a
    or a,0xC0
    ld (hl),a
    inc hl
    ld (hl),0
    ld a,b
    swapnib
    and a,0xF0
    ld (ix+4),a                 ; 256 is 0
    neg
    ld (ix+5),a
    ld (ix+6),0xE3
    ld a,(ix+0)
    jp places_send

places_end:
    pop iy
    pop ix
    ret

    ; Takes slot c from the tile it holds, and gives it to tile iy when all of
    ; that is copied. hl = the low byte of its owner.
places_take:
    push hl
    ld a,(hl)
    inc h
    ld h,(hl)
    ld l,a
    ld a,h
    or a,a
    jr z,places_was_free
    ; the tile can have a copy in another slot, and that one stays. Of an 8-bit
    ; tile, the slot is the first of two.
    inc hl
    inc hl
    inc hl
    ld a,(hl)
    xor a,c
    and a,0xFE
    jr nz,places_was_free
    ld (hl),0xFF                ; NO_SLOT
places_was_free:
    pop hl
    ld a,b
    cp a,16
    jr nz,places_cut
    ld (iy+3),c
    ld a,iyl
    ld (hl),a
    inc h
    ld a,iyh
    ld (hl),a
    ret
places_cut:
    inc h
    ld (hl),0
    ret
__endasm;
}

/*
static void places_find(void)
{
    need_t *n;
    send_t *s = sends;
    tile_t *t;
    uint8_t c;

    for (n = needs; n < need_at; ++n) {
        t = (tile_t *)n->tile;
        if (n->rows == 16 && t->slot != NO_SLOT) {
            (its sprite shows that slot; an earlier need has filled it)
            continue;
        }
        c = (the next free slot down, or the next two up when n->wide);
        if (there is none) {
            n->attribute[0] = HIDDEN;
            n->attribute[1] = 0;
            continue;
        }
        used[c] = picture;
        if (owner[c] && ((tile_t *)owner[c])->slot is c, or the first of the two)
            ((tile_t *)owner[c])->slot = NO_SLOT;
        owner[c] = 0;
        if (n->rows == 16) {
            owner[c] = t;                               // and the next one, when it is wide
            t->slot = c;
        }
        n->attribute[0] = 0xC0 | (c >> 1);
        n->attribute[1] = n->wide ? 0 : 0x80 | ((c & 1) << 6);
        s->select = (c >> 1) | (n->wide ? 0 : (c & 1) << 7);
        s->page = t->page;
        s->from = WIN_A + t->at * 128;
        s->bytes = n->rows * (n->wide ? 16 : 8);
        s->clear = (16 - n->rows) * (n->wide ? 16 : 8);
        ++s;
    }
    send_n = s - sends;
}
*/

/* The places of a beam. A piece of it looks the same all along, so its sprites are
 * drawn 1, 2, 4 or 8 times as wide. */
typedef struct {
    int16_t x;
    uint8_t by;                         /* for attribute 4 */
} stretch_t;
static stretch_t pieces[4];
static uint8_t pieces_n;
static const image_t *piece_image;
static uint8_t piece_palette;

/* The pieces when every tile is in pattern RAM: the attributes, and no more.
 * Returns 0 when one is not. */
static uint8_t pieces_quick(void) __naked __preserves_regs(iyl,iyh)
{
__asm
    ld hl,(_piece_image)
    ld b,(hl)
    inc hl
    inc hl
    inc hl
    push hl
    push bc
    inc hl
    inc hl
    inc hl
pieces_look:
    ld a,(hl)
    inc a
    jr z,pieces_not
    add hl,4
    djnz pieces_look
    pop bc
    pop hl
    ld a,(_thing_y)
    add a,80
    ld (pieces_foot+1),a
    ld de,(_attribute_at)
pieces_tile:
    push bc
    ld a,(hl)
    and a,0xF0
    neg
pieces_foot:
    add a,0
    ld c,a                      ; c = sprite y
    inc hl
    inc hl
    inc hl
    ld a,(hl)
    inc hl
    push hl
    ld hl,(_slots)
    ld l,a
    ld a,(_picture)
    ld (hl),a
    ld a,l
    scf
    rra
    set 6,a
    ld (pieces_three+1),a
    ld a,2
    rra
    rrca
    ld (pieces_four+1),a
    ld a,(_pieces_n)
    ld b,a
    ld hl,_sprite_n
    add a,(hl)
    ld (hl),a
    ld hl,_pieces
pieces_next:
    ld a,(hl)
    inc hl
    add a,32
    ld (de),a
    inc de
    ld a,c
    ld (de),a
    inc de
    ld a,(hl)
    inc hl
    adc a,0                     ; the carry of x + 32
    and a,1
    push hl
    ld hl,_piece_palette
    or a,(hl)
    pop hl
    ld (de),a
    inc de
pieces_three:
    ld a,0
    ld (de),a
    inc de
pieces_four:
    ld a,0
    or a,(hl)
    inc hl
    ld (de),a
    inc de
    djnz pieces_next
    pop hl
    pop bc
    djnz pieces_tile
    ld (_attribute_at),de
    ld l,1
    ret
pieces_not:
    pop bc
    pop hl
    ld l,0
    ret
__endasm;
}

/*
static uint8_t pieces_quick(void)
{
    for each tile t of piece_image: when t->slot is NO_SLOT, return 0
    for each tile t, and each of pieces[]:
        a sprite of t at x, (t->place >> 4) * 16 over thing_y, `by` as wide
    return 1;
}
*/

/* The same by thing_put, for when a tile is not there or is cut. */
static void pieces_slow(uint8_t size) __z88dk_fastcall
{
    const stretch_t *p = pieces;
    uint8_t i, from, *a;

    thing_flip = 0;
    for (i = pieces_n; i; --i, ++p) {
        thing_x = p->x;
        from = sprite_n;
        a = attribute_at + 4;
        thing_put(THING_BEAM, size);
        for (; from < sprite_n && wider_n < WIDER; ++from, a += ATTRIBUTES) {
            wider[wider_n].attribute = a;
            wider[wider_n].by = p->by;
            ++wider_n;
        }
    }
}

void overhead(uint8_t d) __naked __z88dk_fastcall __preserves_regs(iyl,iyh)
{
    (void)d;
__asm
    ld a,l
    add a,a
    ld c,a                      ; c = 2 * d
    ld hl,_proj_s
    add hl,a
    ld e,(hl)
    inc hl
    ld d,(hl)
    ld a,e
    add a,a
    ld a,d
    rla
    ld hl,0x4000+5890           ; TA->size_of
    add hl,a
    ld b,(hl)                   ; b = the size
    ; one and a half times the rows from the horizon over the road
    ld a,d
    srl a
    add a,d
    ld e,a
    ld d,0
    ld a,c
    ld hl,_proj_y
    add hl,a
    ld a,(hl)
    inc hl
    ld h,(hl)
    ld l,a
    or a,a
    sbc hl,de
    ret m
    ret z
    ld (_thing_y),hl
    push bc
    ; its left end
    ld hl,(_beside_lefts)
    ld a,h
    or a,l
    ld a,c
    jr z,overhead_four
    add hl,a
    ld e,(hl)
    inc hl
    ld d,(hl)
    jr overhead_left
overhead_four:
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
    or a,a
    sbc hl,de
    ex de,hl
overhead_left:
    ld hl,_beam_left
    call overhead_end
    ld a,h
    or a,a
    jr z,overhead_from
    jp p,overhead_out
    inc a
    jr nz,overhead_edge
    ld a,l
    cp a,0xF1
    jr nc,overhead_from
overhead_edge:
    ld hl,0xFFF1                ; -15
overhead_from:
    pop bc
    push bc
    push hl
    ld hl,(_beside_rights)
    ld a,c
    add hl,a
    ld e,(hl)
    inc hl
    ld d,(hl)
    ld hl,_beam_right
    call overhead_end
    pop de
    or a,a
    sbc hl,de                   ; hl = its width, de = x
    jp m,overhead_out
    jp z,overhead_out
    ld bc,_pieces
    xor a,a
    ex af,af'                   ; how many
overhead_next:
    ld a,h
    or a,a
    jr nz,overhead_more
    ld a,l
    cp a,129
    jr c,overhead_last
overhead_more:
    ld a,0x18
    call overhead_piece
    add hl,-128
    ld a,e
    add a,128
    ld e,a
    ld a,d
    adc a,0
    ld d,a
    dec a
    jr nz,overhead_next
    jr overhead_put
overhead_last:
    ld h,a                      ; h = the rest, l = the widest that fits
    ld l,128
    ld a,0x18
overhead_fits:
    inc h
    dec h
    jp m,overhead_fit           ; 128
    srl l
    sub a,8
    jr z,overhead_least
    push af
    ld a,h
    cp a,l
    jr nc,overhead_fit_pop
    pop af
    jr overhead_fits
overhead_fit_pop:
    pop af
    jr overhead_fit
overhead_least:
    ld l,16
overhead_fit:
    push af
    call overhead_piece
    ld a,h
    sub a,l
    jr c,overhead_one
    jr z,overhead_one
    ld l,a
    pop af
    ld h,0
    add hl,de
    ex de,hl
    ld l,a
    ld a,d
    dec a
    jr z,overhead_put           ; over 255
    ld a,l
    call overhead_piece
    jr overhead_put
overhead_one:
    pop af
overhead_put:
    ex af,af'
    ld (_pieces_n),a
    pop bc                      ; b = the size
    ld hl,(_quick+THING_BEAM*8)
    ld a,b
    add a,a
    add hl,a
    ld e,(hl)
    inc hl
    ld d,(hl)
    ld (_piece_image),de
    ld a,(_quick+THING_BEAM*8+2)
    ld (_piece_palette),a
    push bc
    ld a,(_quick+THING_BEAM*8+3)
    or a,a
    jr nz,overhead_slow         ; 8-bit tiles
    ld a,(_sprite_n)
    cp a,120
    jr nc,overhead_slow
    ld hl,_thing_y
    ld a,(_thing_clip)
    cp a,(hl)
    jr c,overhead_slow
    call _pieces_quick
    ld a,l
    or a,a
    jr z,overhead_slow
overhead_out:
    pop bc
    ret
overhead_slow:
    pop bc
    ld l,b
    jp _pieces_slow

    ; a piece at de, a as wide, to (bc)
overhead_piece:
    push af
    ld a,e
    ld (bc),a
    inc bc
    ld a,d
    ld (bc),a
    inc bc
    pop af
    ld (bc),a
    inc bc
    ex af,af'
    inc a
    ex af,af'
    ret

    ; hl = de / 16 + entry b of the signed bytes at hl
overhead_end:
    ld a,b
    add hl,a
    ld a,(hl)
    ld b,4
    bsra de,b
    ld l,a
    add a,a
    sbc a,a
    ld h,a
    add hl,de
    ret
__endasm;
}

/*
void overhead(uint8_t d)
{
    uint8_t size = SIZE_AT(proj_s[d]), s = 16, by = 0;
    int16_t x, w;

    thing_y = proj_y[d] - ((proj_s[d] >> 8) + (proj_s[d] >> 9));
    x = ((beside_lefts ? beside_lefts[d] : proj_x[d] - proj_w[d]) >> 4) + beam_left[size];
    if (thing_y <= 0 || x > 255)
        return;
    if (x < -15)
        x = -15;
    w = (beside_rights[d] >> 4) + beam_right[size] - x;
    if (w <= 0)
        return;
    for (pieces_n = 0; w > 128 && x < 256; x += 128, w -= 128)
        pieces[pieces_n++] = (stretch_t){ x, 0x18 };
    if (x < 256) {
        for (; s * 2 <= w && s < 128; s *= 2)
            by += 8;
        pieces[pieces_n++] = (stretch_t){ x, by };
        if (w > s && x + w - s < 256)
            pieces[pieces_n++] = (stretch_t){ x + w - s, by };
    }
    if (the tiles are 8 bits, or cut, or !pieces_quick())
        pieces_slow(size);
}
*/

void things_end(void)
{
    const wider_t *w;
    uint8_t *p;
    uint8_t n;

    places_find();
    for (n = wider_n, w = wider; n; --n, ++w)
        *w->attribute |= w->by;
    /* hide the sprites that only the last picture had */
    p = attribute_at + 3;
    for (n = sprite_n; n < sprite_last; ++n) {
        *p = HIDDEN;
        p += ATTRIBUTES;
    }
}

/* Copies the tiles of sends[] and the attributes to the sprite hardware. */
static uint16_t send_bytes;             /* of attributes */

static void send(void) __naked __preserves_regs(iyl,iyh)
{
__asm
    push ix
    ; the zxnDMA: from memory to port 0x5B
    ld hl,send_ready
    ld bc,0x0B6B                ; 11 bytes
    otir
    ld a,(_send_n)
    or a,a
    jr z,send_attributes
    ld ixl,a
    ld hl,_send_room
send_next:
    ld a,(hl)
    inc hl
    ld bc,0x303B
    out (c),a
    ld a,(hl)
    inc hl
    nextreg 0x52,a
    ld e,(hl)
    inc hl
    ld d,(hl)
    inc hl
    ld b,(hl)
    inc hl
    ld a,0x7D
    out (0x6B),a
    ld a,e
    out (0x6B),a
    ld a,d
    out (0x6B),a
    ld a,b
    out (0x6B),a
    cp a,1
    ld a,0
    rla                         ; 1 when the low byte is 0: 256 bytes
    out (0x6B),a
    ld a,0xCF
    out (0x6B),a
    ld a,0x87
    out (0x6B),a
    ld a,(hl)
    inc hl
    or a,a
    jr z,send_whole
    ; the clear rows of a cut tile
    ld b,a
    ld a,(hl)
    ld c,0x5B
send_clear:
    out (c),a
    djnz send_clear
send_whole:
    inc hl
    dec ixl
    jr nz,send_next

send_attributes:
    xor a,a
    ld bc,0x303B
    out (c),a
    ld bc,(_send_bytes)
    ld a,b
    or a,c
    jr z,send_end
    ld a,0x7D
    out (0x6B),a
    ld hl,_attributes
    ld a,l
    out (0x6B),a
    ld a,h
    out (0x6B),a
    ld a,c
    out (0x6B),a
    ld a,b
    out (0x6B),a
    ld a,0xAD
    out (0x6B),a
    ld a,0x57
    out (0x6B),a
    xor a,a
    out (0x6B),a
    ld a,0xCF
    out (0x6B),a
    ld a,0x87
    out (0x6B),a
send_end:
    pop ix
    ret
send_ready:
    defb 0xC3                   ; reset
    defb 0x54,0x02              ; A is memory and counts up
    defb 0x68,0x02              ; B is a port and stays
    defb 0xAD,0x5B,0x00         ; continuous, B is port 0x005B
    defb 0x82                   ; stop at the end
    defb 0x83,0x83
__endasm;
}

/*
static void send(void)
{
    send_t *s = sends;
    uint8_t i;

    for (i = send_n; i; --i, ++s) {
        IO_SPRITE_SLOT = s->select;
        ZXN_WRITE_MMU2(s->page);
        z80_otir((void *)s->from, __IO_SPRITE_PATTERN, s->bytes);
        (s->clear bytes of the clear colour)
    }
    IO_SPRITE_SLOT = 0;
    z80_otir(attributes, __IO_SPRITE_ATTRIBUTE, send_bytes);
}
*/

void *sprites_send(void)
{
    uint8_t n = sprite_n > sprite_last ? sprite_n : sprite_last;

    send_bytes = (uint16_t)n * ATTRIBUTES;
    send();
    sprite_last = sprite_n;
    return 0;
}

/* The tiles of a new stage are not the ones in pattern RAM. */
void *sprites_reset(void)
{
    uint8_t n;

    slots = (uint8_t *)(((uint16_t)slot_room + 255) & 0xFF00);
    memset(slots, 0, 2 * 256 + SLOTS);
    things_ready();
    picture = 0;
    sprite_n = 0;
    sprite_last = SPRITES;
    memset(attributes, 0, sizeof(attributes));
    for (n = 0; n < SPRITES; ++n)
        attributes[n * ATTRIBUTES + 3] = HIDDEN;
    send_n = 0;
    return 0;
}

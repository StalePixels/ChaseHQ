/* Bank ghud: the keys of the original disk (chq.h). */
#include <stdint.h>
#include <arch/zxn.h>

#include "mem/mem.h"
#include "chq.h"
#include "chase/pieces.h"
#include "game/game.h"

/* A piece of the original on the disk: byte = file byte XOR key. */
typedef struct {
    uint16_t len;       /* 0 ends a table */
    uint8_t key;
} key_piece_t;

/* A row for each GROUP_*. */
static const key_piece_t p_common[] = { PIECES_COMMON, { 0, 0 } };
static const key_piece_t p_stage1[] = { PIECES_STAGE1, { 0, 0 } };
static const key_piece_t p_stage2[] = { PIECES_STAGE2, { 0, 0 } };
static const key_piece_t p_stage3[] = { PIECES_STAGE3, { 0, 0 } };
static const key_piece_t p_stage4[] = { PIECES_STAGE4, { 0, 0 } };
static const key_piece_t p_stage5[] = { PIECES_STAGE5, { 0, 0 } };
static const key_piece_t p_title[] = { PIECES_TITLE, { 0, 0 } };
static const key_piece_t p_ending[] = { PIECES_ENDING, { 0, 0 } };
static const key_piece_t p_speech[] = { PIECES_SPEECH, { 0, 0 } };

static const struct {
    const key_piece_t *pieces;
    uint8_t page;
} regions[] = {
    { p_common, DATA_COMMON },
    { p_stage1, DATA_STAGE },
    { p_stage2, DATA_STAGE },
    { p_stage3, DATA_STAGE },
    { p_stage4, DATA_STAGE },
    { p_stage5, DATA_STAGE },
    { p_title, DATA_TITLE },
    { p_ending, DATA_ENDING },
    { p_speech, DATA_SPEECH }
};

/* XORs n bytes with key. 37 T-states a byte. */
static void key_run(uint8_t *p, uint16_t n, uint8_t key) __naked __preserves_regs(iyl,iyh) __z88dk_callee
{
    (void)p;
    (void)n;
    (void)key;
__asm
    pop de                      ; the return address
    pop hl                      ; hl = p
    pop bc                      ; bc = n
    dec sp
    pop af                      ; a = key
    push de
    ld e,a
    ld a,c                      ; b = n mod 256, d = the runs of 256
    dec bc
    inc b
    ld d,b
    ld b,a
key_run_byte:
    ld a,(hl)
    xor a,e
    ld (hl),a
    inc hl
    djnz key_run_byte
    dec d
    jr nz,key_run_byte
    ret
__endasm;
}

/*
void key_run(uint8_t *p, uint16_t n, uint8_t key)
{
    do {
        *p++ ^= key;
    } while (--n);
}
*/

void *data_key(void)
{
    const key_piece_t *p = regions[key_group].pieces;
    uint8_t page = regions[key_group].page, old2 = sp_mmu_slot_get(2);
    uint16_t left, off = 0, n;

    for (; p->len; ++p) {
        left = p->len;
        while (left) {
            n = 8192 - off;
            if (n > left)
                n = left;
            ZXN_WRITE_MMU2(page);
            key_run(SP_PTR(WIN_A) + off, n, p->key);
            left -= n;
            off += n;
            if (off == 8192) {
                off = 0;
                ++page;
            }
        }
    }
    sp_mmu_slot_map(2, old2);
    return 0;
}

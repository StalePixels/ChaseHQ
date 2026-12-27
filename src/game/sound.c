/* The sound, in main memory: sound_frame runs in the frame interrupt. */
#include <stdint.h>
#include <arch/zxn.h>

#include "mem/mem.h"
#include "game/game.h"
#include "game/sound.h"

#define ENGINE_BASE   400           /* AY periods, as the original's */
#define ENGINE_TUNNEL 600
#define SIREN_LOW     0x5A
#define SIREN_HIGH    0x8C
#define SIREN_STEP    6             /* a frame */

clip_t clips[CLIPS];
run_t sound_runs[SOUND_RUNS];
uint8_t sound_run_n;
uint8_t frame_bytes;
uint8_t tune_number;
uint8_t drum_next;

static uint8_t on;
static uint8_t clip_left;           /* frames; 1 more to write silence */
static uint8_t clip_priority;       /* 0 for speech, or the effect's */
static uint8_t clip_page;
static uint8_t clip_drums;
static uint16_t clip_at;            /* at WIN_A */
static uint8_t siren_at, siren_up;
static uint8_t tune_on;
/* The DAC value of a high nibble and, 256 on, of a low one; from a multiple of
 * 256. */
static uint8_t level_room[2 * 256 + 255];
static uint8_t level_page;
static uint8_t rest[2] = { SAMPLE_REST * 17, SAMPLE_REST * 17 };

/* An AY's volumes in 1/255 of the top one. */
static const uint8_t volume[16] = { 0, 3, 4, 5, 8, 12, 16, 27, 32, 52, 75, 95, 126, 162, 205, 255 };

static void ay(uint8_t reg, uint8_t value) __naked __z88dk_callee __preserves_regs(d,e,iyl,iyh)
{
    (void)reg;
    (void)value;
__asm
    pop hl
    ex (sp),hl                  ; h = value, l = reg
    ld bc,0xFFFD
    out (c),l
    ld b,0xBF
    out (c),h
    ret
__endasm;
}
/* The same in C:
static void ay(uint8_t reg, uint8_t value)
{
    IO_AY_REG = reg;
    IO_AY_VALUE = value;
}
 */

/* Puts a frame of samples from `from` into the copper's list. A sample is the
 * low byte of a MOVE, four bytes from the next. When `still` is not 0, `from`
 * is one byte, for all of the frame. */
static uint8_t still;
static void samples_send(const uint8_t *from) __naked __z88dk_fastcall __preserves_regs(iyl,iyh)
{
    (void)from;
__asm
    push ix
    ld a,(_still)
    or a,a
    ld a,0x23                   ; inc hl
    jr z,samples_moves
    xor a,a                     ; nop
samples_moves:
    ld (samples_step),a
    ld a,(_level_page)
    ld d,a
    ld ix,_sound_runs
    ld a,(_sound_run_n)
samples_run:
    ex af,af'
    ld a,(ix+0)
    or a,0xC0                   ; the copper goes on: start at each frame
    nextreg 0x62,a
    ld b,(ix+1)
    ld c,(ix+2)
samples_pair:
    ld e,(hl)
samples_step:
    inc hl
    ld a,b
    nextreg 0x61,a
    add a,8
    ld b,a
    ld a,(de)
    nextreg 0x60,a
    inc d
    ld a,b
    sub a,4
    nextreg 0x61,a
    ld a,(de)
    nextreg 0x60,a
    dec d
    dec c
    jp nz,samples_pair
    inc ix
    inc ix
    inc ix
    ex af,af'
    dec a
    jr nz,samples_run
    pop ix
    ret
__endasm;
}
/* The same in C:
static void samples_send(const uint8_t *from)
{
    const uint8_t *level = (const uint8_t *)((uint16_t)level_page << 8);
    const run_t *r = sound_runs;
    uint8_t n, pairs, low;

    for (n = sound_run_n; n; --n, ++r) {
        ZXN_NEXTREGA(REG_COPPER_CONTROL_H, 0xC0 | r->high);
        low = r->low;
        for (pairs = r->pairs; pairs; --pairs) {
            ZXN_NEXTREGA(REG_COPPER_CONTROL_L, low);
            ZXN_NEXTREGA(REG_COPPER_DATA, level[*from]);
            ZXN_NEXTREGA(REG_COPPER_CONTROL_L, low + 4);
            ZXN_NEXTREGA(REG_COPPER_DATA, level[256 + *from]);
            low += 8;
            if (!still)
                ++from;
        }
    }
}
 */

static void clip_start(uint8_t n, uint8_t priority)
{
    const clip_t *c = &clips[n];

    if (!c->frames)
        return;
    clip_page = c->page;
    clip_at = WIN_A + c->at;
    clip_left = c->frames + 1;
    clip_priority = priority;
}

static void clip_frame(void)
{
    if (speech_next) {
        clip_start(CLIP_SPEECH + speech_next, 0);
        speech_next = 0;
    } else if (drum_next) {
        /* the drum's number is a count of bits: 1, 2 or 8 */
        clip_start(CLIP_DRUMS + (drum_next >> 3 > 2 ? 2 : (drum_next >> 3) - 1), 1);
        drum_next = 0;
    } else if (fx_next && (clip_left < 2 || fx_priority <= clip_priority)) {
        clip_start(CLIP_FX + fx_next, fx_priority);
    }
    fx_next = fx_priority = 0;
    if (!clip_left)
        return;
    still = 0;
    if (!--clip_left) {
        still = 1;
        samples_send(rest);
        return;
    }
    ZXN_WRITE_MMU2(clip_page);
    ZXN_WRITE_MMU3(clip_page + 1);
    samples_send((const uint8_t *)clip_at);
    clip_at += frame_bytes;
    if (clip_at >= WIN_B) {
        clip_at -= WIN_B - WIN_A;
        ++clip_page;
    }
}

static uint16_t engine_was;             /* what the chip has; 0 for something else */
static uint8_t mixer_was;

static void engine_frame(void)
{
    uint16_t period;
    uint8_t mixer = 0x3F, n;

    IO_AY_REG = AY_CHIP1;
    if (siren && !tune_on) {
        if (siren_up) {
            siren_at += SIREN_STEP;
            if (siren_at >= SIREN_HIGH)
                siren_up = 0;
        } else {
            siren_at -= SIREN_STEP;
            if (siren_at < SIREN_LOW)
                siren_up = 1;
        }
        ay(0, siren_at);
        ay(1, 0);
        ay(2, siren_at - 4);
        ay(3, 0);
        ay(8, 14);
        ay(9, 12);
        mixer = 0x3C;
    }
    if (tune_on || caught >= CAUGHT_ARREST) {   /* only the tune */
        ay(7, 0x3F);
        ay(10, 0);
        engine_was = 0;
        return;
    }
    n = turbo_time;
    if (n) {
        ay(6, n & 31);
        ay(4, n + 10);
        ay(5, 0);
        ay(10, 13);
        ay(7, mixer & 0x1B);
        engine_was = 0;
        return;
    }
    mixer &= 0x3B;
    /* (255 - speed / 2) * 4, or * 8 in high gear, by finer steps */
    period = (510 - speed) * 2;
    if (gear)
        period <<= 1;
    period += in_tunnel ? ENGINE_TUNNEL : ENGINE_BASE;
    if (period == engine_was && mixer == mixer_was)
        return;
    engine_was = period;
    mixer_was = mixer;
    ay(4, (uint8_t)period);
    ay(5, (uint8_t)(period >> 8));
    ay(10, in_tunnel ? 12 : 15);
    ay(7, mixer);
}

void sound_frame(void)
{
    uint8_t a, b;

    if (!on)
        return;
    a = ZXN_READ_MMU2();
    b = ZXN_READ_MMU3();
    if (tune || tune_on) {
        ZXN_WRITE_MMU2(DATA_TITLE);
        ZXN_WRITE_MMU3(DATA_TITLE + 1);
        if (tune) {
            tune = 0;
            tune_on = 1;
            tune_number = TUNE_ARREST;
            sp_far16(tune_start, SP_BANK16(BANK_GHUD));
        }
        if (!sp_far16(tune_frame, SP_BANK16(BANK_GHUD)))
            tune_on = 0;
    }
    clip_frame();
    engine_frame();
    ZXN_WRITE_MMU2(a);
    ZXN_WRITE_MMU3(b);
}

void sound_quiet(void)
{
    uint8_t chip, i;

    on = 0;
    engine_was = 0;
    for (chip = AY_CHIP2; chip; ++chip) {
        IO_AY_REG = chip;
        ay(7, 0x3F);
        for (i = 8; i < 11; ++i)
            ay(i, 0);
    }
    if (sound_run_n && clip_left) {
        still = 1;
        samples_send(rest);
    }
    clip_left = 0;
    tune_on = 0;
}

void sound_hold(uint8_t held)
{
    uint8_t left = clip_left, was = tune_on;

    if (held) {
        sound_quiet();
        clip_left = left;
        tune_on = was;
    } else {
        on = 1;
    }
}

void sound_start(void)
{
    siren_at = SIREN_HIGH;
    siren_up = 0;
    fx_next = fx_priority = drum_next = 0;
    on = 1;
}

void sound_init(void)
{
    uint8_t *table = (uint8_t *)(((uint16_t)level_room + 255) & 0xFF00);
    uint16_t i;

    level_page = (uint8_t)((uint16_t)table >> 8);
    for (i = 0; i < 256; ++i) {
        table[i] = SAMPLE_REST_DAC + (int8_t)(((int16_t)volume[(uint8_t)i >> 4] - volume[SAMPLE_REST]) * 5 / 9);
        table[256 + i] = SAMPLE_REST_DAC + (int8_t)(((int16_t)volume[i & 15] - volume[SAMPLE_REST]) * 5 / 9);
    }
    /* bit 3: the DACs; bit 1: three AY chips */
    ZXN_WRITE_REG(REG_PERIPHERAL_3, ZXN_READ_REG(REG_PERIPHERAL_3) | 0x0A);
    sound_quiet();
}

/* Bank front: the sound of these screens. sound.c in main memory plays the
 * samples, and tune.c the AY music. Here are the copper's list that carries the
 * samples, and the drums on their own: those after the title music and those of
 * the end screen. */
#include <stdint.h>
#include <arch/zxn.h>
#include <intrinsic.h>

#include "copper/copper.h"
#include "mem/mem.h"
#include "front/inside.h"

/* --- the copper ------------------------------------------------------------*/

/* The framework's words have the byte that goes first in their low half. */
static void copper(uint16_t instruction)
{
    ZXN_NEXTREGA(REG_COPPER_DATA_16, (uint8_t)instruction);
    ZXN_NEXTREGA(REG_COPPER_DATA_16, (uint8_t)(instruction >> 8));
}

/* A sample on every second line, as in the engine's list (viewset.c) but with
 * no colours. */
static void list_make(void)
{
    static run_t first[SOUND_RUNS];
    uint16_t line, at = 0, value, from = tick_line + SOUND_AHEAD;
    uint8_t n = 0, start = 0, i;
    run_t *r = first;

    from &= ~3U;
    if (from >= (uint16_t)frame_bytes * 4)
        from = 0;
    first[0].pairs = 0;
    ZXN_NEXTREG(REG_COPPER_CONTROL_L, 0);
    ZXN_NEXTREG(REG_COPPER_CONTROL_H, SP_COPPER_STOP);
    for (line = 0; line < (uint16_t)frame_bytes * 4; line += 4, at += 8) {
        /* a pair of samples is inside one 256 bytes of the copper's memory */
        value = at + 3;
        if (line == from || (uint8_t)value < 8) {
            if (r->pairs) {
                ++r;
                ++n;
            }
            r->pairs = 0;
        }
        if (line == from)
            start = n;
        if (!r->pairs) {
            r->high = (uint8_t)(value >> 8);
            r->low = (uint8_t)value;
        }
        ++r->pairs;
        copper(SP_COPPER_WAIT(line, 0));
        copper(SP_COPPER_MOVE(SAMPLE_REG, SAMPLE_REST_DAC));
        copper(SP_COPPER_WAIT(line + 2, 0));
        copper(SP_COPPER_MOVE(SAMPLE_REG, SAMPLE_REST_DAC));
    }
    ++n;
    copper(SP_COPPER_HALT);
    for (i = 0; i < n; ++i)
        sound_runs[i] = first[(uint8_t)(start + i) < n ? start + i : start + i - n];
    sound_run_n = n;
}

void sound_open(void)
{
    intrinsic_di();
    list_make();
    front_music = MUSIC_NONE;
    /* only samples and the tune: no engine and no siren */
    caught = CAUGHT_ARREST;
    siren = tune = 0;
    speech_next = 0;
    sound_start();
    front_sound = 1;
    ZXN_NEXTREG(REG_COPPER_CONTROL_H, SP_COPPER_FRAME);
    intrinsic_ei();
}

void sound_close(void)
{
    intrinsic_di();
    front_sound = 0;
    front_music = MUSIC_NONE;
    sound_quiet();
    ZXN_NEXTREG(REG_COPPER_CONTROL_H, SP_COPPER_STOP);
}

void music_play(uint8_t n)
{
    intrinsic_di();
    front_music = MUSIC_NONE;
    tune_number = n;
    ZXN_WRITE_MMU2(DATA_TITLE);
    ZXN_WRITE_MMU3(DATA_TITLE + 1);
    sp_far16(tune_start, SP_BANK16(BANK_GHUD));
    front_music = MUSIC_TUNE;
    intrinsic_ei();
}

/* --- drums on their own ----------------------------------------------------*/

/* A script has pairs: how many times, and the offset of a stream. A stream has
 * the frames of a step, then a byte for each step, to a 1. */
#define SCRIPT_TITLE  0xFA9DU       /* the drums after the title music */
#define STREAMS_TITLE 0xFAA4U
#define SCRIPT_END    0x762BU
#define STREAMS_END   0x7642U

static uint8_t ending;
static uint16_t script, streams, stream, step_at;
static uint8_t repeats, frames, frames_left, short_by;

/* These run in the interrupt, and front_frame puts the windows back. */
static uint8_t drum_byte(uint16_t a)
{
    if (ending) {
        ZXN_WRITE_MMU2(DATA_ENDING);
        return *(const uint8_t *)(a - STAGE_BASE + WIN_A);
    }
    ZXN_WRITE_MMU3(DATA_TITLE + 1);
    return *(const uint8_t *)(a - 0x8000U);
}

/* The next stream. Returns 0 at the end of the script. */
static uint8_t stream_next(void)
{
    uint8_t n;

    if (repeats && --repeats)
        return 1;
    for (;;) {
        n = drum_byte(script);
        if (n == 0xFE)
            return 0;
        if (n != 0xFF)
            break;
        script = ((uint16_t)drum_byte(script + 2) << 8) | drum_byte(script + 1);
        if (ending)
            script = script - 0xF53CU + SCRIPT_END;     /* where it was moved to */
    }
    repeats = n;
    stream = streams + drum_byte(script + 1);
    script += 2;
    frames = drum_byte(stream++);
    return 1;
}

void *drums_frame(void)
{
    uint8_t b, k;

    if (--frames_left)
        return (void *)1;
    while ((b = drum_byte(step_at)) == 1) {
        if (!stream_next())
            return 0;
        step_at = stream;
    }
    ++step_at;
    /* a grace note lasts a frame, taken off the next one */
    frames_left = frames - short_by;
    short_by = 0;
    if (b & 0x80) {
        frames_left = 1;
        short_by = 1;
        b &= 0x7F;
    }
    k = b & 7;
    if (k) {
        if (ending) {
            /* two samples, and noise of two lengths */
            fx_next = k == 3 && b >> 3 > 4 ? FX_OBSTACLE : k + FX_SQUEAL;
            fx_priority = 1;
        } else {
            drum_next = b;
        }
    }
    return (void *)1;
}

void drums_play(uint8_t end)
{
    intrinsic_di();
    front_music = MUSIC_NONE;
    ending = end;
    script = end ? SCRIPT_END : SCRIPT_TITLE;
    streams = end ? STREAMS_END : STREAMS_TITLE;
    repeats = 0;
    short_by = 0;
    frames_left = 1;
    stream_next();
    step_at = stream;
    front_music = MUSIC_DRUMS;
    intrinsic_ei();
}

/* --- the end screen's drums as samples -------------------------------------*/

#define PAGE_CLIPS    12
#define SAMPLE_T      449           /* a second line, in the original's T-states */
#define DRUM_X        0x74F5U
#define DRUM_X_BYTES  94
#define DRUM_Y        0x7553U
#define DRUM_Y_BYTES  160
#define CLIPS_OURS    4             /* over the effects 2 to 5 */

static clip_t clips_before[CLIPS_OURS];
static uint16_t out;
static uint16_t left, lit;
static uint8_t half;

static void sample(uint8_t v)
{
    uint8_t *p = (uint8_t *)(WIN_B + out);

    if (half) {
        *p |= v;
        ++out;
    } else {
        *p = v << 4;
    }
    half ^= 1;
}

/* The speaker is on or off for t T-states. */
static void pulse(uint16_t t, uint8_t on)
{
    /* the AY level for a fifteenth of the way from silence to the top */
    static const uint8_t level[16] = { 9, 9, 10, 10, 11, 11, 12, 12, 13, 13, 13, 14, 14, 14, 15, 15 };
    uint16_t part;

    while (t) {
        part = t < left ? t : left;
        t -= part;
        left -= part;
        if (on)
            lit += part;
        if (!left) {
            sample(level[(uint8_t)(lit / 30)]);
            left = SAMPLE_T;
            lit = 0;
        }
    }
}

static void clip_begin(uint8_t n)
{
    clip_t *c = &clips[CLIP_FX + FX_LANDING + n];

    c->page = PAGE_CLIPS;
    c->at = out;
    left = SAMPLE_T;
    lit = 0;
    half = 0;
}

static void clip_end(uint8_t n)
{
    clip_t *c = &clips[CLIP_FX + FX_LANDING + n];
    uint16_t bytes;
    uint8_t count = 0;

    if (half)
        sample(SAMPLE_REST);
    for (bytes = out - c->at; bytes > frame_bytes; bytes -= frame_bytes)
        ++count;
    for (; bytes < frame_bytes; ++bytes) {
        sample(SAMPLE_REST);
        sample(SAMPLE_REST);
    }
    c->frames = count + 1;
}

/* Eight bits of each byte, 78 T-states a bit. */
static void drum_clip(uint8_t n, uint16_t from, uint8_t bytes)
{
    uint8_t b, k;

    clip_begin(n);
    for (; bytes; --bytes) {
        ZXN_WRITE_MMU2(DATA_ENDING);
        b = *(const uint8_t *)(from - STAGE_BASE + WIN_A);
        ++from;
        for (k = 8; k; --k) {
            pulse(78, b & 0x80);
            b = (uint8_t)(b << 1) | (b >> 7);
        }
        pulse(28, b & 1);
    }
    clip_end(n);
}

static void noise_clip(uint8_t n, uint8_t d)
{
    uint8_t c;

    clip_begin(n);
    for (; d; --d) {
        for (c = 50; c; --c) {
            pulse(150, 0);
            if (random() & 0x10) {
                pulse((uint16_t)(uint8_t)(24 - d) * 13 + 20, 0);
                pulse((uint16_t)d * 13 + 11, 1);
            }
        }
    }
    clip_end(n);
}

/* Puts them in the place of four effects of the engine, or the effects back. */
void ending_clips(uint8_t on)
{
    uint8_t i;

    if (!on) {
        for (i = 0; i < CLIPS_OURS; ++i)
            clips[CLIP_FX + FX_LANDING + i] = clips_before[i];
        return;
    }
    for (i = 0; i < CLIPS_OURS; ++i)
        clips_before[i] = clips[CLIP_FX + FX_LANDING + i];
    ZXN_WRITE_MMU3(PAGE_CLIPS);
    out = 0;
    drum_clip(0, DRUM_X, DRUM_X_BYTES);
    drum_clip(1, DRUM_Y, DRUM_Y_BYTES);
    noise_clip(3, 9);
    noise_clip(2, 3);
}

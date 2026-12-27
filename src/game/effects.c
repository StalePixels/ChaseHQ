/* Bank ghud: makes the original's beeper sounds into samples, once. Each one
 * is a routine of the original that holds the speaker on and off for so many
 * T-states of its 3.5 MHz CPU. pulse() does the same on paper, and a sample is
 * the part of its time that the speaker was on. The tables and the arguments
 * are the original's, from the loaded data. */
#include <stdint.h>
#include <arch/zxn.h>

#include "game/game.h"
#include "game/sound.h"

#define SAMPLE_T      449           /* a second line, in the original's T-states */

#define EFFECTS       0x891A        /* D, E and a routine for each */
#define CRASH_BITS    0x895A
#define CRASH_BYTES   93
#define THUD_TIMES    0x89CD
#define THUD_COUNT    32
#define SPEECHES      0x8122
#define DRUM_1        0xF8F2U
#define DRUM_1_BYTES  0x68
#define DRUM_2        0xF95AU
#define DRUM_2_BYTES  0xE0

static uint8_t bits[224];
static uint16_t out;                /* in the page */
static uint16_t left, lit;          /* T-states of the sample */
static uint8_t half;                /* a nibble waits */
static uint8_t loud;                /* sixteenths */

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
    /* the AY level for a sixteenth of the way from silence to the top */
    static const uint8_t level[16] = { 9, 9, 10, 10, 11, 11, 12, 12, 13, 13, 13, 14, 14, 14, 15, 15 };
    uint16_t part;

    while (t) {
        part = t < left ? t : left;
        t -= part;
        left -= part;
        if (on)
            lit += part;
        if (!left) {
            sample(level[(uint8_t)(((uint8_t)(lit / 30) * loud) >> 4)]);
            left = SAMPLE_T;
            lit = 0;
        }
    }
}

static void clip_begin(uint8_t n)
{
    clips[n].page = PAGE_SOUND;
    clips[n].at = out;
    left = SAMPLE_T;
    lit = 0;
    half = 0;
    loud = 16;
}

/* Fills the last frame with silence. */
static void clip_end(uint8_t n)
{
    uint16_t bytes;
    uint8_t frames = 0;

    if (half)
        sample(SAMPLE_REST);
    bytes = out - clips[n].at;
    while (bytes > frame_bytes) {
        bytes -= frame_bytes;
        ++frames;
    }
    for (; (uint8_t)bytes < frame_bytes; ++bytes) {
        sample(SAMPLE_REST);
        sample(SAMPLE_REST);
    }
    clips[n].frames = frames + 1;
}

/* n bytes of bits[], `count` bits of each. A byte goes round as its bits go
 * out, so that the next time is not the same. */
static void bits_play(uint8_t n, uint8_t count)
{
    uint8_t i, k, b;

    for (i = 0; i < n; ++i) {
        b = bits[i];
        for (k = count; k; --k) {
            pulse(78, b & 0x80);
            b = (uint8_t)(b << 1) | (b >> 7);
        }
        bits[i] = b;
        pulse(28, b & 1);
    }
}

/* Bursts of noise: a pulse of d for half of the times. */
static void noise(uint8_t d, uint8_t e)
{
    uint8_t c;

    for (; d; --d) {
        for (c = e; c; --c) {
            pulse(150, 0);
            if (random() & 0x10) {
                pulse((uint16_t)(uint8_t)(24 - d) * 13 + 20, 0);
                pulse((uint16_t)d * 13 + 11, 1);
            }
        }
    }
}

static void thud(uint8_t d)
{
    uint8_t i, on = 0;

    for (i = 0; i < THUD_COUNT; ++i) {
        pulse((uint16_t)bits[i] * (uint8_t)((d << 4) + 23), on);
        on ^= 1;
    }
}

static void beep(uint8_t d)
{
    uint8_t c, h;

    for (c = 20; c; --c) {
        for (h = 5; h; --h) {
            pulse((uint16_t)d * 16 + (24 - c) * 13 + 30, 0);
            pulse(c * 13 + 15, 1);
        }
    }
}

static void bits_get(uint8_t page, const uint8_t *from, uint8_t n)
{
    uint8_t i;

    ZXN_WRITE_MMU2(page);
    ZXN_WRITE_MMU3(page + 1);
    for (i = 0; i < n; ++i)
        bits[i] = from[i];
    ZXN_WRITE_MMU3(PAGE_SOUND);
}

void *effects_make(void)
{
    static const uint8_t drum_bits[3] = { 1, 2, 8 };
    uint8_t n, i, d, e;
    uint16_t length, from;

    ZXN_WRITE_MMU2(DATA_COMMON);
    for (n = 1; n <= 5; ++n) {
        length = *(const uint16_t *)(SPEECHES - COMMON_BASE + WIN_A + (uint8_t)((n - 1) << 2));
        from = *(const uint16_t *)(SPEECHES + 2 - COMMON_BASE + WIN_A + (uint8_t)((n - 1) << 2));
        clips[n].page = DATA_SPEECH + ((uint8_t)(from >> 13) & 1);
        clips[n].at = from & 0x1FFF;
        clips[n].frames = (uint8_t)(length / frame_bytes);
    }

    ZXN_WRITE_MMU3(PAGE_SOUND);
    out = 0;
    for (n = FX_SQUEAL; n <= FX_BOW; ++n) {
        ZXN_WRITE_MMU2(DATA_COMMON);
        d = *(const uint8_t *)(EFFECTS - COMMON_BASE + WIN_A + (uint8_t)((n - 1) << 2) + 1);
        e = *(const uint8_t *)(EFFECTS - COMMON_BASE + WIN_A + (uint8_t)((n - 1) << 2));
        clip_begin(CLIP_FX + n);
        switch (n) {
        case FX_SQUEAL:
        case FX_PASSING:
            /* these come often: under the engine, not over it */
            loud = 8;
        case FX_WALL:
            noise(d, e);
            break;
        case FX_LANDING:
        case FX_OBSTACLE:
            bits_get(DATA_COMMON, (const uint8_t *)(THUD_TIMES - COMMON_BASE + WIN_A), THUD_COUNT);
            thud(d);
            break;
        case FX_CRASH_CAR:
        case FX_CRASH:
            /* again and again, quieter each time, for a longer crash */
            bits_get(DATA_COMMON, (const uint8_t *)(CRASH_BITS - COMMON_BASE + WIN_A), CRASH_BYTES);
            for (i = 0; i < 6; ++i) {
                loud = 16 - i * 2;
                bits_play(CRASH_BYTES, d);
            }
            break;
        default:
            beep(d);
        }
        clip_end(CLIP_FX + n);
    }
    for (n = 0; n < 3; ++n) {
        clip_begin(CLIP_DRUMS + n);
        bits_get(DATA_TITLE, (const uint8_t *)(DRUM_2 - 0x8000U), DRUM_2_BYTES);
        bits_play(DRUM_2_BYTES, drum_bits[n]);
        clip_end(CLIP_DRUMS + n);
    }
    return 0;
}

/* Bank ghud: the player of the original's AY music, on the second sound chip,
 * so that it does not touch the engine and the siren. It reads the music data
 * at the original's addresses less 0x8000 (docs/dsk-map.md, "Title music").
 * sound_frame calls tune_frame each fiftieth with the data in the windows. */
#include <stdint.h>
#include <string.h>

#include "game/game.h"
#include "game/sound.h"

#define AT(a)         ((const uint8_t *)((a) - 0x8000U))
#define NOTE_PERIODS  0xEFBCU
#define ARPEGGIOS     0xF07CU
#define ENVELOPES     0xF123U
#define TUNES         0xF225U
#define DRUM_SCRIPTS  0xFA75U
#define DRUM_STREAMS  0xFAA4U

/* what a row does */
#define DO_ALTERNATE  0x01          /* every other frame is noise */
#define DO_BEND       0x02
#define DO_SLIDE      0x04
#define DO_SLIDE_UP   0x08
#define DO_ENVELOPE   0x10

#define VIBRATO       0x01
#define VIBRATO_HALF  0x02
#define VIBRATO_UP    0x04

typedef struct {
    uint8_t doing;
    uint8_t odd;                    /* changes each frame */
    uint8_t wait, length;           /* rows */
    const uint8_t *at;              /* in the phrase */
    uint16_t list;                  /* the list of phrases */
    uint8_t list_at;
    uint8_t repeats;
    uint16_t repeat;                /* the phrase that repeats */
    uint8_t transpose;
    uint8_t note, volume;
    const uint8_t *arp, *arp_at;
    const uint8_t *env, *env_at;
    uint8_t env_rate, env_wait;
    int16_t bent;
    int8_t bend;
    uint8_t bend_wait;
    uint8_t vibrato, vib_depth, vib_step, vib_at;
    uint8_t noisy;                  /* a note sets the noise's pitch */
    uint8_t click;
    uint8_t mixer;                  /* its bits of register 7 */
} channel_t;

static channel_t channels[3];
static uint8_t tempo, tempo_left;
static uint8_t transpose_all;
static uint8_t noise, mixer;
static uint8_t noise_note;
static uint8_t playing;

static const uint8_t *drum_script, *drum_from, *drum_at;
static uint8_t drum_left, drum_tempo, drum_repeats, drum_short;

static uint16_t word(uint16_t a)
{
    return *(const uint16_t *)AT(a);
}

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

/* The next phrase of a channel. */
static void phrase_next(channel_t *c)
{
    uint16_t a, w;

    if (c->repeats && --c->repeats) {
        c->at = AT(c->repeat);
        return;
    }
    c->transpose = 0;
    for (;;) {
        a = c->list + c->list_at;
        w = word(a);
        if (!w) {
            c->list_at = 0;
            continue;
        }
        if (w == 1) {
            c->transpose = *AT(a + 2);
            c->list_at += 3;
            continue;
        }
        if (w == 2) {
            c->repeats = *AT(a + 2);
            c->repeat = w = word(a + 3);
            c->list_at += 5;
        } else {
            c->list_at += 2;
        }
        c->at = AT(w);
        return;
    }
}

/* A row: commands, then a note, a rest or a tie. */
static void row(channel_t *c)
{
    uint8_t b;

    c->doing = 0;
    for (;;) {
        b = *c->at++;
        if (b < 0x80) {
            c->note = b + c->transpose;
            if (c->noisy)
                noise_note = c->note;
            c->arp_at = c->arp;
            c->env_at = c->env;
            c->volume = *c->env;
            c->env_wait = c->env_rate;
            c->doing |= DO_ENVELOPE;
            break;
        }
        if (b >= 0xE0) {
            c->length = b - 0xDF;
            continue;
        }
        if (b >= 0xD0) {
            c->env = AT(word(ENVELOPES + ((uint8_t)(b - 0xD0) << 1)));
            c->env_rate = c->env[-1];
            continue;
        }
        if (b >= 0xB8) {
            c->arp = AT(ARPEGGIOS + (uint8_t)(b - 0xB8));
            c->arp += *c->arp;
            c->arp_at = c->arp;
            continue;
        }
        if (b >= 0xB0) {
            tempo = b - 0xAF;
            continue;
        }
        b &= 0x7F;                  /* the commands from 0x80 */
        switch (b) {
        case 0x00:
            c->volume = 0;
            goto done;
        case 0x01:
            c->vibrato = 0;
            break;
        case 0x02:
            c->vibrato = VIBRATO;
            break;
        case 0x03:
            c->vibrato = VIBRATO | VIBRATO_HALF;
            break;
        case 0x04:
            c->bent = 0;
            c->bend = (int8_t)*c->at++;
            c->bend_wait = *c->at++;
            c->doing |= DO_BEND;
            break;
        case 0x05:
            c->doing |= DO_SLIDE;
            break;
        case 0x06:
            c->doing |= DO_SLIDE | DO_SLIDE_UP;
            break;
        case 0x07:
            phrase_next(c);
            break;
        case 0x08:
            c->vib_step = *c->at++;
            c->vib_at = c->vib_depth = *c->at++;
            break;
        case 0x09:
            transpose_all = *c->at++;
            break;
        case 0x0A:
            mixer = (mixer & ~c->mixer) | (c->mixer & 0x38);
            c->noisy = 0;
            break;
        case 0x0B:
            mixer = (mixer & ~c->mixer) | (c->mixer & 0x07);
            c->noisy = 1;
            break;
        case 0x0C:
            mixer &= ~c->mixer;
            c->noisy = 1;
            break;
        case 0x0D:
            c->doing |= DO_ALTERNATE;
            break;
        case 0x0E:
            playing = 0;
            return;
        case 0x0F:
            goto done;
        case 0x10:
            c->click = 0xFF;
            break;
        default:
            c->click = 0;
        }
    }
done:
    c->wait = c->length;
    if (c->click)
        c->click = 0xFF;
}

/* A frame of a channel: its period. The volume is in c->volume. */
static uint16_t tone(channel_t *c, uint8_t *mix)
{
    uint16_t period;
    int16_t swing;
    uint8_t n, i, bits;

    if ((c->doing & DO_ENVELOPE) && c->env_wait-- == 0) {
        c->env_wait = c->env_rate;
        if (!(c->env_at[1] & 0x80))
            c->volume = *++c->env_at;
    }
    n = *c->arp_at++;
    if (n & 0x80) {
        n &= 0x7F;
        c->arp_at = c->arp;
    }
    n += c->note + transpose_all;
    period = word(NOTE_PERIODS + (uint8_t)(n << 1));
    if (c->vibrato) {
        if (!(c->vibrato & VIBRATO_HALF) || !c->odd) {
            if (c->vibrato & VIBRATO_UP) {
                c->vib_at += c->vib_step;
                if (c->vib_at >= (uint8_t)(c->vib_depth << 1)) {
                    c->vib_at = c->vib_depth << 1;
                    c->vibrato &= ~VIBRATO_UP;
                }
            } else if (c->vib_at < c->vib_step) {
                c->vib_at = 0;
                c->vibrato |= VIBRATO_UP;
            } else {
                c->vib_at -= c->vib_step;
            }
        }
        swing = (int16_t)c->vib_at - c->vib_depth;
        /* twice as wide for each octave down */
        for (i = n << 1; i < 0x60; i += 0x18)
            swing += swing;
        period += swing;
    }
    if (c->doing & DO_BEND) {
        if (c->bend_wait > 1)
            --c->bend_wait;
        else
            c->bent += c->bend;
        period += c->bent;
    }
    c->odd ^= 1;
    bits = mixer;
    if ((c->doing & DO_ALTERNATE) && c->odd) {
        bits = 7;
        noise = noise_note ^ 8;
    }
    *mix = (*mix & ~c->mixer) | (bits & c->mixer);
    if (c->click & 0x80) {
        c->click = 0x7F;
        *mix &= ~(c->mixer & 0x38);
        noise = 0x41;
    }
    return period;
}

/* --- the drums, which are samples ------------------------------------------*/

/* Takes the next stream of the script. Returns 0 at the end of the tune. */
static uint8_t drums_next(void)
{
    if (drum_repeats && --drum_repeats)
        return 1;
    while (*drum_script == 0xFF)
        drum_script = AT(*(const uint16_t *)(drum_script + 1));
    if (*drum_script == 0xFE)
        return 0;
    drum_repeats = *drum_script++;
    drum_from = AT(DRUM_STREAMS + *drum_script++);
    drum_tempo = *drum_from++;
    return 1;
}

static void drums(void)
{
    uint8_t b;

    if (--drum_left)
        return;
    while (*drum_at == 1) {
        if (!drums_next()) {
            playing = 0;
            return;
        }
        drum_at = drum_from;
    }
    b = *drum_at++;
    /* a grace note lasts a frame, taken off the next one */
    drum_left = drum_tempo - drum_short;
    drum_short = 0;
    if (b & 0x80) {
        drum_left = 1;
        drum_short = 1;
        b &= 0x7F;
    }
    if (b & 7)
        drum_next = b;
}

/* --- calls -----------------------------------------------------------------*/

void *tune_start(void)
{
    uint8_t i;
    uint16_t a = TUNES + tune_number * 7;
    channel_t *c = channels;

    memset(channels, 0, sizeof(channels));
    tempo = *AT(a);
    ++a;
    for (i = 0; i < 3; ++i, ++c, a += 2) {
        c->list = word(a);
        c->wait = 1;
        c->length = 1;
        c->arp = c->arp_at = AT(ARPEGGIOS + *AT(ARPEGGIOS));
        c->env = c->env_at = AT(word(ENVELOPES));
        c->mixer = 0x09 << i;
        phrase_next(c);
    }
    transpose_all = noise_note = 0;
    mixer = 0x38;
    tempo_left = 1;
    drum_script = AT(word(DRUM_SCRIPTS + (tune_number << 1)));
    drum_repeats = 0;
    drum_short = 0;
    drum_left = 1;
    drums_next();
    drum_at = drum_from;
    playing = 1;
    return 0;
}

/* Returns 0 when the tune has ended. */
void *tune_frame(void)
{
    uint8_t i, mix = 0x3F;
    uint16_t period;
    channel_t *c;

    if (playing && !--tempo_left) {
        for (i = 0, c = channels; i < 3 && playing; ++i, ++c) {
            if (!--c->wait)
                row(c);
            else if (c->doing & DO_SLIDE)
                c->note += c->doing & DO_SLIDE_UP ? 1 : -1;
        }
        tempo_left = tempo;
    }
    if (playing)
        drums();
    IO_AY_REG = AY_CHIP2;
    if (!playing) {
        for (i = 8; i < 11; ++i)
            ay(i, 0);
        IO_AY_REG = AY_CHIP1;
        return 0;
    }
    noise = noise_note;
    for (i = 0, c = channels; i < 3; ++i, ++c) {
        period = tone(c, &mix);
        ay(i << 1, (uint8_t)period);
        ay((i << 1) + 1, (uint8_t)(period >> 8));
        ay(8 + i, c->volume);
    }
    ay(6, noise);
    ay(7, mix);
    IO_AY_REG = AY_CHIP1;
    return (void *)1;
}

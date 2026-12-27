/* Bank front: the end screen. It runs the original's end script: four pictures
 * one after the other, the four of them together, a handshake over them, and
 * texts, with drums. The first press goes on to the final score and the second
 * one leaves.
 *
 * The original fades by the colours of its cells. Here a picture that fades is
 * drawn again in the nearest colours of the palette, darker by an eighth each
 * time, so each picture fades on its own. The handshake is sprites over the
 * pictures. */
#include <stdint.h>
#include <string.h>
#include <arch/zxn.h>

#include "front/inside.h"

#define SCRIPT        0x5CFEU
#define SCRIPT_SCORE  0x5DE3U       /* where the first press goes on */
#define SCRIPT_WAIT   0x5E04U       /* and what runs after the last command */

#define LEVELS        8             /* of brightness; 8 is all of it */
#define FADE_STEPS    2             /* from one to the next */
#define SHOTS         4
#define SHOT_W        104
#define SHOT_H        64

#define SHAKE_X       96
#define SHAKE_Y       104
#define SHAKE_STEPS   4
#define SHAKE_TILES   12            /* 4 x 3 */

/* Six palette entries for the text, which no picture uses here. */
#define TEXT_WHITE    40
#define TEXT_CYAN     43

/* The bonus at the end: a thousand times 5000. */
#define BONUS_TIMES   1000
#define BONUS_EACH    5

/* --- the palette -----------------------------------------------------------*/

#define OWN_FIRST     128           /* the pictures' colours */
#define OWN           128
static uint8_t red[OWN], green[OWN], blue[OWN];     /* 0 to 7 */
static uint8_t nearest[512];        /* the entry for each colour of the Next */
static uint8_t darker[OWN];         /* the entry for a darker one of each */

static void colours_read(void)
{
    uint8_t i, high, low;

    ZXN_NEXTREG(REG_PALETTE_CONTROL, RPC_SELECT_LAYER_2_PALETTE_0);
    for (i = 0; i < OWN; ++i) {
        ZXN_NEXTREGA(REG_PALETTE_INDEX, OWN_FIRST + i);
        high = ZXN_READ_REG(REG_PALETTE_VALUE_8);
        low = ZXN_READ_REG(REG_PALETTE_VALUE_16) & 1;
        red[i] = high >> 5;
        green[i] = (high >> 2) & 7;
        blue[i] = (uint8_t)((high & 3) << 1) | low;
    }
}

#define PAGE_QUEUE    13            /* 512 words */
#define NONE          PIC_TRANSPARENT

/* Fills nearest[]: every colour of the palette goes into its place, and from
 * there to its neighbours, one step at a time, until the cube is full. */
static void nearest_make(void)
{
    /* a step up or down in blue, green or red */
    static const uint16_t by[3] = { 1, 8, 64 };
    uint16_t *queue = (uint16_t *)WIN_B;
    uint16_t at, to, first = 0, last = 0;
    uint8_t i, k, v, high, low;

    ZXN_WRITE_MMU3(PAGE_QUEUE);
    memset(nearest, NONE, sizeof(nearest));
    i = 0;
    do {
        if (i == NONE || (uint8_t)(i - TEXT_WHITE) < 6)
            continue;
        ZXN_NEXTREGA(REG_PALETTE_INDEX, i);
        high = ZXN_READ_REG(REG_PALETTE_VALUE_8);
        low = ZXN_READ_REG(REG_PALETTE_VALUE_16) & 1;
        at = ((uint16_t)high << 1) | low;
        if (nearest[at] == NONE) {
            nearest[at] = i;
            queue[last++] = at;
        }
    } while (++i);
    while (first < last) {
        at = queue[first++];
        for (k = 0; k < 6; ++k) {
            v = (uint8_t)(at >> (uint8_t)((k >> 1) * 3)) & 7;
            if (v == (k & 1 ? 7 : 0))
                continue;
            to = k & 1 ? at + by[k >> 1] : at - by[k >> 1];
            if (nearest[to] == NONE) {
                nearest[to] = nearest[at];
                queue[last++] = to;
            }
        }
    }
}

static uint8_t nearest_of(uint8_t r, uint8_t g, uint8_t b)
{
    return nearest[((uint16_t)r << 6) | (uint8_t)(g << 3) | b];
}

static uint8_t part(uint8_t v, uint8_t level)
{
    return (uint8_t)(v * level + 4) >> 3;
}

static void darker_make(uint8_t level)
{
    uint8_t i;

    for (i = 0; i < OWN; ++i)
        darker[i] = level == LEVELS ? OWN_FIRST + i
                                    : nearest_of(part(red[i], level), part(green[i], level), part(blue[i], level));
}

static void colour_set(uint8_t select, uint8_t n, uint8_t r, uint8_t g, uint8_t b)
{
    ZXN_NEXTREGA(REG_PALETTE_CONTROL, select);
    ZXN_NEXTREGA(REG_PALETTE_INDEX, n);
    ZXN_NEXTREGA(REG_PALETTE_VALUE_16, (uint8_t)(r << 5) | (uint8_t)(g << 2) | (b >> 1));
    ZXN_NEXTREGA(REG_PALETTE_VALUE_16, b & 1);
}

static void text_level(uint8_t level)
{
    static const uint8_t of[6][3] = {
        { 5, 5, 5 }, { 6, 6, 6 }, { 7, 7, 6 }, { 1, 4, 5 }, { 3, 6, 7 }, { 5, 7, 7 }
    };
    uint8_t i;

    for (i = 0; i < 6; ++i)
        colour_set(RPC_SELECT_LAYER_2_PALETTE_0, TEXT_WHITE + i,
                   part(of[i][0], level), part(of[i][1], level), part(of[i][2], level));
}

static void shake_level(uint8_t level)
{
    uint8_t i;

    for (i = 0; i < OWN; ++i) {
        if (i != PIC_TRANSPARENT - OWN_FIRST)
            colour_set(RPC_SELECT_SPRITES_PALETTE_0, OWN_FIRST + i,
                       part(red[i], level), part(green[i], level), part(blue[i], level));
    }
    ZXN_NEXTREG(REG_PALETTE_CONTROL, RPC_SELECT_LAYER_2_PALETTE_0);
}

/* --- the pictures ----------------------------------------------------------*/

typedef struct {
    uint8_t used;
    uint8_t n;                      /* which picture */
    uint8_t x, y;
    uint8_t level;                  /* that it has on the screen */
    uint8_t want;
} shot_t;
static shot_t shots[SHOTS];
static uint8_t shot_next;
uint8_t shot_turn;

/* A row through darker[]. */
static void row_dark(const uint8_t *from, uint8_t *to) __naked __z88dk_callee __preserves_regs(iyl,iyh)
{
    (void)from;
    (void)to;
__asm
    pop bc
    pop hl
    pop de
    push bc
    ld b,104                    ; SHOT_W
row_dark_byte:
    ld a,(hl)
    inc hl
    push hl
    ld hl,_darker - 128
    add hl,a
    ld a,(hl)
    pop hl
    ld (de),a
    inc de
    djnz row_dark_byte
    ret
__endasm;
}

/*
static void row_dark(const uint8_t *from, uint8_t *to)
{
    uint8_t i;

    for (i = 0; i < SHOT_W; ++i)
        *to++ = darker[*from++ - OWN_FIRST];
}
*/

static void shot_put(const shot_t *s)
{
    shape_t p;
    uint8_t row, y = s->y;
    const uint8_t *from;

    shape_get(PIC_ENDING_PICTURE1 + s->n, &p);
    darker_make(s->level);
    ZXN_WRITE_MMU2(p.page);
    from = (const uint8_t *)(WIN_A + p.off);
    for (row = SHOT_H; row; --row, ++y, from += SHOT_W) {
        ZXN_WRITE_MMU3(screen + (y >> 5));
        row_dark(from, (uint8_t *)(WIN_B | ((uint16_t)(y & 31) << 8) | s->x));
    }
}

/* One picture that is not as bright as it should be goes on by a level. The
 * pictures take turns, and all of them have theirs in FADE_STEPS steps. */
static void shots_fade(uint8_t steps)
{
    uint8_t i, n = shots[1].used ? 2 : (steps & 1);

    for (i = SHOTS; i && n; --i) {
        shot_t *s = &shots[shot_turn];

        shot_turn = (shot_turn + 1) & 3;
        if (!s->used || s->level == s->want)
            continue;
        s->level += s->level < s->want ? 1 : -1;
        shot_put(s);
        --n;
        if (!s->level)
            s->used = 0;
    }
}

/* --- the handshake ---------------------------------------------------------*/

static uint8_t shake_on, shake_at, shake_n, shake_bright, shake_want;

static void shake_load(void)
{
    shape_t s;
    uint8_t f, tx, ty, y, x;
    const uint8_t *p;

    for (f = 0; f < 4; ++f) {
        shape_get(PIC_ENDING_HANDSHAKE1 + f, &s);
        ZXN_WRITE_MMU2(s.page);
        for (ty = 0; ty < 3; ++ty) {
            for (tx = 0; tx < 4; ++tx) {
                IO_SPRITE_SLOT = f * SHAKE_TILES + (ty << 2) + tx;
                p = (const uint8_t *)(WIN_A + s.off + (uint16_t)(ty << 4) * 64 + (tx << 4));
                for (y = 0; y < 16; ++y, p += 64) {
                    for (x = 0; x < 16; ++x)
                        IO_SPRITE_PATTERN = (uint8_t)(ty << 4) + y < s.h ? p[x] : PIC_TRANSPARENT;
                }
            }
        }
    }
}

static void shake_put(void)
{
    static const uint8_t order[6] = { 0, 1, 2, 3, 2, 1 };
    uint8_t i, x;

    IO_SPRITE_SLOT = 0;
    for (i = 0; i < SHAKE_TILES; ++i) {
        x = SHAKE_X + 32 + ((i & 3) << 4);
        IO_SPRITE_ATTRIBUTE = x;
        IO_SPRITE_ATTRIBUTE = SHAKE_Y + 32 + ((i >> 2) << 4);
        IO_SPRITE_ATTRIBUTE = 0;
        IO_SPRITE_ATTRIBUTE = shake_on ? 0x80 | (order[shake_n] * SHAKE_TILES + i) : 0;
    }
}

static void shake_begin(uint8_t level)
{
    shake_on = 1;
    shake_bright = shake_want = level;
    shake_level(level);
}

static void shake_step(void)
{
    if (!shake_on)
        return;
    if (++shake_at == SHAKE_STEPS) {
        shake_at = 0;
        if (++shake_n == 6)
            shake_n = 0;
        shake_put();
    }
}

/* --- the script ------------------------------------------------------------*/

#define DO_NOTHING    0
#define DO_IN         1
#define DO_OUT        2
#define DO_OUT_SLOW   3

static uint16_t at;
static uint8_t doing, wait;
static uint8_t text_bright, text_want;
static uint8_t skipped;             /* the first press */
static uint8_t score_shown;         /* the next text is the score */

static void screen_clear(void)
{
    box_fill(0, PLAYFIELD_Y, 255, 128, 0);
    memset(shots, 0, sizeof(shots));
    shot_next = 0;
    shake_on = 0;
    shake_put();
}

/* A screen address of the original. */
static uint8_t x_of(uint16_t a)
{
    return (uint8_t)(a & 31) << 3;
}

static uint8_t y_of(uint16_t a)
{
    return (uint8_t)((uint8_t)(a >> 8) & 0x18) << 3 | (uint8_t)((uint8_t)a & 0xE0) >> 2;
}

static void shot_begin(void)
{
    static const uint16_t from[4] = { 0x60E1U, 0x6489U, 0x6831U, 0x6BD9U };
    uint16_t a = data_word(at), to = data_word(at + 2);
    shot_t *s = &shots[shot_next];

    at += 4;
    for (s->n = 0; s->n < 3 && from[s->n] != a; ++s->n)
        ;
    s->used = 1;
    s->x = x_of(to);
    s->y = y_of(to);
    s->level = s->want = 0;
    shot_next = (shot_next + 1) & 3;
}

static void text_draw(void)
{
    uint8_t ink = orig(at), c, x, y, i = 0, d, any = 0;
    uint16_t to = data_word(at + 1);

    at += 3;
    x = x_of(to);
    y = y_of(to);
    do {
        c = orig(at++);
        if (score_shown) {
            /* the original writes the score into this text */
            d = score[3 - (i >> 1)];
            d = i & 1 ? d & 15 : d >> 4;
            any |= d;
            char_put(x, y, any ? '0' + d : ' ', 1, 7);
            ++i;
        } else {
            char_put(x, y, c, 1, (ink & 7) == 7 ? 7 : 5);
        }
        x += 8;
    } while (!(c & 0x80));
    score_shown = 0;
}

static void score_add(uint8_t thousands)
{
    uint8_t i, low, high, carry = thousands << 4;

    /* thousands are the high digit of the second byte */
    for (i = 1; i < 4 && carry; ++i) {
        low = score[i] & 15;
        high = (score[i] >> 4) + (carry >> 4);
        low += carry & 15;
        carry = 0;
        if (low > 9) {
            low -= 10;
            ++high;
        }
        if (high > 9) {
            high -= 10;
            carry = 1;
        }
        score[i] = (uint8_t)(high << 4) | low;
    }
}

/* The last bonus runs into the panel. */
static void bonus_run(void)
{
    uint16_t n = BONUS_TIMES;
    uint8_t i, tick = 0;

    front_music = MUSIC_NONE;
    skipped = 1;
    while (n) {
        for (i = 0; i < BONUS_EACH && n; ++i, --n)
            score_add(5);
        step_wait();
        panel_score();
        if (!(tick++ & 3)) {
            fx_next = FX_BIP;
            fx_priority = 1;
        }
    }
    score_shown = 1;
}

/* Runs commands up to one that takes time. */
static void script_run(void)
{
    uint8_t c, i, slow;

    for (;;) {
        c = orig(at++);
        slow = 0;
        switch (c) {
        case 1:                     /* a picture on black */
            screen_clear();
        case 2:                     /* one more picture */
            shot_begin();
            break;
        case 3:
            for (i = 0; i < SHOTS; ++i)
                shots[i].want = shots[i].used ? LEVELS : 0;
            text_want = LEVELS;
            doing = DO_IN;
            wait = 16;
            return;
        case 6:
            slow = 1;
        case 5:
        case 4:
            for (i = 0; i < SHOTS; ++i)
                shots[i].want = 0;
            text_want = 0;
            doing = slow ? DO_OUT_SLOW : DO_OUT;
            if (c != 5)
                shake_want = 0;
            wait = slow ? 32 : 16;
            return;
        case 8:
            shake_n = 0;
            shake_at = SHAKE_STEPS - 1;
            shake_begin(LEVELS);
        case 9:
        case 7:
            doing = DO_NOTHING;
            wait = orig(at++);
            return;
        case 11:
            screen_clear();
            text_bright = text_want = 0;
        case 10:
            text_draw();
            break;
        case 12:
            radio_start(data_word(at));
            at += 2;
            break;
        case 13:
            bonus_run();
            break;
        default:
            at = SCRIPT_WAIT;
        }
    }
}

static void fades_step(uint8_t n)
{
    shots_fade(n);
    if (n & (doing == DO_OUT_SLOW ? 3 : 1))
        return;
    if (text_bright != text_want) {
        text_bright += text_bright < text_want ? 1 : -1;
        text_level(text_bright);
    }
    if (shake_on && shake_bright != shake_want) {
        --shake_bright;
        shake_level(shake_bright);
        if (!shake_bright) {
            shake_on = 0;
            shake_put();
        }
    }
}

/* --- the screen ------------------------------------------------------------*/

void *ending_show(void)
{
    static const uint8_t shades[8][3] = {
        { 0 }, { 0 }, { 0 }, { 0 }, { 0 },
        { TEXT_CYAN, TEXT_CYAN + 1, TEXT_CYAN + 2 }, { 0 }, { TEXT_WHITE, TEXT_WHITE + 1, TEXT_WHITE + 2 }
    };
    uint8_t n = 0, held = 1, in, turn = PASS_STEPS;

    data_page = DATA_ENDING;
    data_base = STAGE_BASE;
    screen_begin();
    files_map();
    load_palette(SET_ENDING, RPC_SELECT_LAYER_2_PALETTE_0);
    load_palette(SET_ENDING, RPC_SELECT_SPRITES_PALETTE_0);
    text_shades = shades;
    text_level(0);
    colours_read();
    nearest_make();
    panel_score();
    ending_clips(1);
    shake_load();
    sprites_hide();
    sprites_show();
    screen_clear();
    at = SCRIPT;
    skipped = score_shown = 0;
    text_bright = text_want = 0;
    wait = 1;
    doing = DO_NOTHING;
    playfield_show(1);
    sound_open();
    drums_play(1);

    for (;;) {
        step_wait();
        ++n;
        if (!--wait)
            script_run();
        shake_step();
        fades_step(n);
        if (--turn)
            continue;
        turn = PASS_STEPS;
        radio_pass();
        in = controls_read() & IN_GEAR;
        if (in && !held) {
            if (skipped)
                break;
            skipped = 1;
            front_music = MUSIC_NONE;
            wait = 1;
            at = SCRIPT_SCORE;
            radio_stop();
        }
        held = in;
    }
    sound_close();
    ending_clips(0);
    playfield_show(0);
    sprites_hide();
    screen_end();
    return 0;
}

/* Bank front: drawing on the Layer 2 that is shown, text in the original's main
 * font, the panel's score, and the radio. */
#include <stdint.h>
#include <string.h>
#include <arch/zxn.h>

#include "mem/mem.h"
#include "front/inside.h"

uint8_t screen;
uint8_t data_page;
uint16_t data_base;

/* --- the original's data ---------------------------------------------------*/

uint8_t orig(uint16_t a)
{
    uint8_t page = data_page;

    if (data_base != 0xC000U && a >= COMMON_BASE) {
        a -= COMMON_BASE;
        page = DATA_COMMON;
    } else {
        a -= data_base;
    }
    ZXN_WRITE_MMU2(page + (uint8_t)(a >> 13));
    return *(const uint8_t *)(WIN_A + (a & 0x1FFF));
}

uint16_t data_word(uint16_t a)
{
    uint8_t low = orig(a);

    return ((uint16_t)orig(a + 1) << 8) | low;
}

/* --- time ------------------------------------------------------------------*/

void step_wait(void)
{
    uint8_t now = front_steps;

    while (front_steps == now)
        ;
}

void steps_wait(uint8_t n)
{
    for (; n; --n)
        step_wait();
}

/* --- Layer 2 ---------------------------------------------------------------*/

/* Row y of the screen at x, in WIN_B. */
static uint8_t *row_at(uint8_t x, uint8_t y)
{
    ZXN_WRITE_MMU3(screen + (y >> 5));
    return (uint8_t *)(WIN_B | ((uint16_t)(y & 31) << 8) | x);
}

void row_put(uint8_t x, uint8_t y, const uint8_t *from, uint8_t w)
{
    memcpy(row_at(x, y), from, w);
}

void box_fill(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t colour)
{
    for (; h; --h, ++y)
        memset(row_at(x, y), colour, w);
}

void shape_get(uint16_t n, shape_t *s)
{
    pic_t p;                        /* on the stack, which pic_get can reach */

    pic_get(n, &p);
    s->page = p.page;
    s->off = p.off;
    s->w = (uint8_t)p.w;
    s->h = (uint8_t)p.h;
}

/* Copies w bytes but the clear ones. 45 T-states for each. */
static void row_mix(const uint8_t *from, uint8_t *to, uint8_t w) __naked __z88dk_callee __preserves_regs(iyl,iyh)
{
    (void)from;
    (void)to;
    (void)w;
__asm
    pop bc
    pop hl
    pop de
    dec sp
    pop af                      ; a = w
    push bc
    ld b,a
row_mix_byte:
    ld a,(hl)
    inc hl
    cp a,0xE3
    jr z,row_mix_clear
    ld (de),a
row_mix_clear:
    inc de
    djnz row_mix_byte
    ret
__endasm;
}

/*
static void row_mix(const uint8_t *from, uint8_t *to, uint8_t w)
{
    do {
        if (*from != PIC_TRANSPARENT)
            *to = *from;
        ++from;
        ++to;
    } while (--w);
}
*/

/* `rows` rows of a shape from row `from` on, over what is there. */
void shape_put(const shape_t *s, uint8_t x, uint8_t y, uint16_t from, uint8_t rows)
{
    const uint8_t *p = (const uint8_t *)(WIN_A + s->off + from * s->w);

    ZXN_WRITE_MMU2(s->page);
    for (; rows; --rows, ++y, p += s->w)
        row_mix(p, row_at(x, y), s->w);
}

/* Sprites over the playfield, inside its black edges. */
void sprites_show(void)
{
    ZXN_NEXTREG(REG_CLIP_WINDOW_CONTROL, 0x02);
    ZXN_NEXTREG(REG_CLIP_WINDOW_SPRITES, 16);
    ZXN_NEXTREG(REG_CLIP_WINDOW_SPRITES, 239);
    ZXN_NEXTREG(REG_CLIP_WINDOW_SPRITES, PLAYFIELD_Y);
    ZXN_NEXTREG(REG_CLIP_WINDOW_SPRITES, 191);
    ZXN_NEXTREGA(REG_SPRITE_LAYER_SYSTEM, 0x40 | RSLS_LAYER_PRIORITY_USL | RSLS_SPRITES_VISIBLE);
}

/* --- text ------------------------------------------------------------------*/

#define FONT_BASE     85            /* the first of the font's three colours */

const uint8_t shades_bright[8][3] = {
    { 4, 5, 6 }, { 92, 93, 94 }, { 35, 37, 38 }, { 116, 117, 118 },
    { 68, 69, 70 }, { 100, 102, 103 }, { 44, 46, 47 }, { 85, 86, 87 }
};
const uint8_t (*text_shades)[3];
uint8_t text_paper;

static shape_t font, mini;

void char_put(uint8_t x, uint8_t y, uint8_t c, uint8_t tall, uint8_t ink)
{
    uint8_t row[8], r, k, i, g = glyph_of(c);
    const uint8_t *shade = text_shades[ink];
    const uint8_t *q;

    for (r = 0; r < 7; ++r) {
        memset(row, text_paper, 8);
        if (g != 0xFF) {
            ZXN_WRITE_MMU2(font.page);
            q = (const uint8_t *)(WIN_A + font.off + ((uint16_t)g * 7 + r) * 8);
            for (k = 0; k < 8; ++k) {
                i = *q++;
                if (i != PIC_TRANSPARENT)
                    row[k] = shade[(uint8_t)(i - FONT_BASE)];
            }
        }
        row_mix(row, row_at(x, y), 8);
        ++y;
        if (tall) {
            row_mix(row, row_at(x, y), 8);
            ++y;
        }
    }
}

/* Positioned text: a colour, with bit 7 for single height, a screen address
 * and the string. */
uint16_t text_one(uint16_t a)
{
    uint8_t ink = orig(a), low = orig(a + 1), high = orig(a + 2), c, x, y;

    x = (uint8_t)(low & 31) << 3;
    y = (uint8_t)((high & 0x18) << 3) | (uint8_t)((low & 0xE0) >> 2) | (high & 7);
    a += 3;
    do {
        c = orig(a++);
        char_put(x, y, c, !(ink & 0x80), ink & 7);
        x += 8;
    } while (!(c & 0x80));
    return a;
}

void text_all(uint16_t a)
{
    while (orig(a))
        a = text_one(a);
}

/* --- the panel -------------------------------------------------------------*/

static void lights_change(const uint8_t *from, const uint8_t *to)
{
    uint8_t x, y, i, c;
    uint8_t *p;

    for (y = 8; y < 48; ++y) {
        p = row_at(0, y);
        x = 0;
        do {
            if (x == 48)
                x = 208;
            c = p[x];
            for (i = 0; i < LIGHTS; ++i) {
                if (c == from[i])
                    p[x] = to[i];
            }
        } while (++x);
    }
}

void screen_begin(void)
{
    screen = ZXN_READ_REG(REG_LAYER_2_RAM_PAGE) << 1;
    lights_change(light_engine, light_own);
    playfield_clear(screen);
    shape_get(PIC_FONTS_MAIN, &font);
    shape_get(PIC_FONTS_MINI, &mini);
    text_shades = shades_bright;
    text_paper = NO_PAPER;
}

/* --- the radio -------------------------------------------------------------*/

#define FACE_X        176
#define FACE_Y        8
#define FACE_ROWS     40
#define LINE_X        8
#define LINE_Y        53
#define LINE_CHARS    47
#define MINI_PITCH    5
#define MINI_COLOUR   25
#define NOISE_PASSES  4
#define PAUSE_PASSES  10

#define RADIO_IDLE    0
#define RADIO_BEGIN   1
#define RADIO_TALKS   2
#define RADIO_ENDS    3

uint8_t radio_on;
static uint8_t noise_left, pause_left, line_n;
static uint16_t block_at, text_next;
static uint8_t cursor_lit;

/* The line has the panel's own colour, from the edge of its picture. */
static void line_box(uint8_t x, uint8_t w)
{
    uint8_t i;
    shape_t s;

    shape_get(PIC_PANEL_BITMAP, &s);
    for (i = 0; i < 6; ++i) {
        ZXN_WRITE_MMU2(s.page + 1);
        memset(row_at(x, LINE_Y + i), *(const uint8_t *)(WIN_A + ((uint16_t)(LINE_Y + i - 32) << 8) + 128), w);
    }
}

static void cursor(uint8_t on)
{
    uint8_t x = LINE_X + line_n * MINI_PITCH;

    if (line_n >= LINE_CHARS || on == cursor_lit)
        return;
    cursor_lit = on;
    if (on)
        box_fill(x, LINE_Y, MINI_PITCH - 1, 6, MINI_COLOUR);
    else
        line_box(x, MINI_PITCH - 1);
}

static void line_clear(void)
{
    line_box(LINE_X, 240);
    line_n = 0;
    cursor_lit = 0;
}

static uint8_t mini_of(uint8_t c)
{
    if (c >= 'A' && c <= 'Z')
        return c - 'A';
    switch (c) {
    case '.': return 26;
    case ',': return 27;
    case '!': return 28;
    case 0x27: return 30;               /* an apostrophe */
    }
    return 29;
}

static void face_noise(void)
{
    static const uint8_t grey[4] = { 0, 2, 4, 6 };
    uint8_t row[32], y, x, r;

    for (y = 0; y < FACE_ROWS; ++y) {
        for (x = 0; x < 32; x += 4) {
            r = random();
            row[x] = grey[r & 3];
            row[x + 1] = grey[(r >> 2) & 3];
            row[x + 2] = grey[(r >> 4) & 3];
            row[x + 3] = grey[r >> 6];
        }
        row_put(FACE_X, FACE_Y + y, row, 32);
    }
}

void radio_start(uint16_t block)
{
    block_at = block;
    radio_on = RADIO_BEGIN;
}

void radio_stop(void)
{
    line_clear();
    noise_left = NOISE_PASSES;
    radio_on = RADIO_ENDS;
}

/* Who speaks, then the first of the texts. */
static void block_begin(void)
{
    shape_t s;
    uint8_t c = orig(block_at++);

    while (c == 0xFC) {
        /* one of three blocks */
        c = random();
        c = c < 0x55 ? 0 : c < 0xAA ? 2 : 4;
        block_at = data_word(block_at + c);
        c = orig(block_at++);
    }
    if (c && c < 4) {
        shape_get(PIC_FACES_NANCY + c - 1, &s);
        shape_put(&s, FACE_X, FACE_Y, 0, FACE_ROWS);
    }
}

static void text_begin(void)
{
    line_clear();
    text_next = data_word(block_at);
    block_at += 2;
}

/* Once a pass, by the original's timing: static while a face comes or goes, a
 * character a pass, and a pause after each text. */
void radio_pass(void)
{
    uint8_t c;

    switch (radio_on) {
    case RADIO_BEGIN:
        radio_on = RADIO_TALKS;
        line_clear();
        noise_left = NOISE_PASSES;
        pause_left = 0;
        face_noise();
        return;
    case RADIO_ENDS:
        if (--noise_left) {
            face_noise();
        } else {
            box_fill(FACE_X, FACE_Y, 32, FACE_ROWS, 0);
            radio_on = RADIO_IDLE;
        }
        return;
    case RADIO_IDLE:
        return;
    }
    if (noise_left) {
        if (--noise_left) {
            face_noise();
            return;
        }
        block_begin();
        text_begin();
        return;
    }
    if (pause_left) {
        --pause_left;
        cursor(pause_left & 1);
        if (pause_left)
            return;
        c = orig(block_at);
        if (c == 0xFF) {
            radio_stop();
        } else if (c == 0xFE) {
            block_at = data_word(block_at + 1);
            line_clear();
            noise_left = NOISE_PASSES;
        } else {
            text_begin();
        }
        return;
    }
    cursor(0);
    c = orig(text_next++);
    if (line_n < LINE_CHARS) {
        shape_put(&mini, LINE_X + line_n * MINI_PITCH, LINE_Y, mini_of(c & 0x7F) * 6, 6);
        ++line_n;
    }
    if (c & 0x80)
        pause_left = PAUSE_PASSES;
    else
        cursor(1);
}

void *screens_reset(void)
{
    radio_on = RADIO_IDLE;
    shot_turn = 0;
    return 0;
}

/* The caller has hidden the playfield. */
void screen_end(void)
{
    if (radio_on) {
        line_clear();
        box_fill(FACE_X, FACE_Y, 32, FACE_ROWS, 0);
    }
    playfield_clear(screen);
    lights_rest();
    lights_change(light_own, light_engine);
}

/* Bank ghud: the panel, the radio messages, and the text over the playfield.
 *
 * The panel is the top 64 rows of both Layer 2 buffers. It is drawn once, and a
 * change goes into both. What changes often is on the tilemap, over the panel
 * and the playfield: the digits, the big text and the damage bar. The tilemap
 * is moved up one row, so that its cells are where the digits are.
 *
 * The text is the original's, read from the loaded data. docs/dsk-map.md has
 * its forms: overlay text, and chatter blocks. */
#include <stdint.h>
#include <string.h>
#include <arch/zxn.h>
#include <z80.h>

#include "tilemap/tilemap.h"
#include "game/game.h"
#include "game/hud.h"
#include "game/panel.h"

/* --- places ----------------------------------------------------------------*/

/* in page PAGE_HUD, at WIN_A */
#define FACES         (WIN_A)       /* nancy, raymond, tony, target or pilot */
#define FACE_BYTES    1280
#define MINI          (WIN_A + 4 * FACE_BYTES)
#define FACE_X        176
#define FACE_Y        8
#define LINE_X        8
#define LINE_Y        53
#define LINE_CHARS    47
#define MINI_PITCH    5

static const uint8_t light_from[LIGHTS] = LIGHTS_FROM;
static const uint8_t light_to[LIGHTS] = COL_LIGHTS;
static uint16_t light_colour[LIGHTS];   /* RRRGGGBB, then the last blue bit */

static uint16_t ground_colour[2];       /* the same, of the ground */
static uint16_t front_colour;
static uint8_t walls;                   /* it has the colour of the wall now */

static uint8_t line_paper[6];           /* the colour of each row of the line */

/* --- Layer 2 ---------------------------------------------------------------*/

static const uint8_t buffers[2] = { L2_BANK * 2, L2_BACK * 2 };

/* n bytes with the zxnDMA. */
static uint8_t dma_list[] = {
    0xC3,
    0x7D, 0, 0, 0, 0,           /* from A to B, and how many */
    0x54, 0x02, 0x50, 0x02,     /* both are memory and count up, in 2 T-states */
    0xAD, 0, 0,                 /* all at once */
    0x82, 0xCF, 0x87
};

static void dma_copy(uint8_t *to, const uint8_t *from, uint16_t n)
{
    *(uint16_t *)(dma_list + 2) = (uint16_t)from;
    *(uint16_t *)(dma_list + 4) = n;
    *(uint16_t *)(dma_list + 11) = (uint16_t)to;
    z80_otir(dma_list, 0x6B, sizeof(dma_list));
}

/* Copies w pixels, 0 for 256, to row y of the panel at x, in both buffers. */
static void panel_put(uint8_t x, uint8_t y, const uint8_t *from, uint8_t w)
{
    uint8_t i;
    uint8_t *to = (uint8_t *)(WIN_B + ((uint16_t)(y & 31) << 8) + x);

    for (i = 0; i < 2; ++i) {
        ZXN_WRITE_MMU3(buffers[i] + (y >> 5));
        if (w >= 24 || !w)
            dma_copy(to, from, w ? w : 256);
        else
            memcpy(to, from, w);
    }
}

static void panel_fill(uint8_t x, uint8_t y, uint8_t colour, uint8_t w)
{
    uint8_t i;
    uint8_t *to = (uint8_t *)(WIN_B + ((uint16_t)(y & 31) << 8) + x);

    for (i = 0; i < 2; ++i) {
        ZXN_WRITE_MMU3(buffers[i] + (y >> 5));
        if (w >= 24) {
            /* each byte from the one before it */
            *to = colour;
            dma_copy(to + 1, to, w - 1);
        } else {
            memset(to, colour, w);
        }
    }
}

/* A picture from the font at MINI, or a face, over what is there. */
static void glyph_put(uint8_t x, uint8_t y, const uint8_t *from, uint8_t h)
{
    uint8_t row[8], i, k, c;
    uint8_t *to;

    for (; h; --h, ++y) {
        memcpy(row, from, 8);
        from += 8;
        for (i = 0; i < 2; ++i) {
            ZXN_WRITE_MMU3(buffers[i] + (y >> 5));
            to = (uint8_t *)(WIN_B + ((uint16_t)(y & 31) << 8) + x);
            for (k = 0; k < 8; ++k) {
                c = row[k];
                if (c != PIC_TRANSPARENT)
                    to[k] = c;
            }
        }
    }
}

/* --- start-up --------------------------------------------------------------*/

static void picture_map(uint16_t n, pic_t *p)
{
    ZXN_WRITE_MMU2(PAGE_PICS);
    memcpy(p, (const pic_t *)WIN_A + n, sizeof(pic_t));
}

/* Reads a colour of Layer 2's palette. */
static uint16_t colour_get(uint8_t n)
{
    uint16_t c;

    ZXN_NEXTREG(REG_PALETTE_CONTROL, RPC_SELECT_LAYER_2_PALETTE_0);
    ZXN_NEXTREGA(REG_PALETTE_INDEX, n);
    c = (uint16_t)ZXN_READ_REG(REG_PALETTE_VALUE_8) << 8;
    return c | (ZXN_READ_REG(REG_PALETTE_VALUE_16) & 1);
}

static void colour_set(uint8_t select, uint8_t n, uint16_t c)
{
    ZXN_NEXTREGA(REG_PALETTE_CONTROL, select);
    ZXN_NEXTREGA(REG_PALETTE_INDEX, n);
    ZXN_NEXTREGA(REG_PALETTE_VALUE_16, (uint8_t)(c >> 8));
    ZXN_NEXTREGA(REG_PALETTE_VALUE_16, (uint8_t)c & 1);
    ZXN_NEXTREG(REG_PALETTE_CONTROL, RPC_SELECT_LAYER_2_PALETTE_0);
}

/* The panel, with the colours of the lights changed to their own. */
static void panel_make(void)
{
    static uint8_t row[256];
    pic_t p;
    uint8_t y, x, i;

    picture_map(PIC_PANEL_BITMAP, &p);
    for (y = 0; y < 64; ++y) {
        ZXN_WRITE_MMU2(p.page + (y >> 5));
        memcpy(row, (const uint8_t *)(WIN_A + p.off + ((uint16_t)(y & 31) << 8)), 256);
        if (y >= 8 && y < 48) {
            x = 0;
            do {
                if (x == 48)
                    x = 208;
                for (i = 0; i < LIGHTS; ++i) {
                    if (row[x] == light_from[i])
                        row[x] = light_to[i];
                }
            } while (++x);
        }
        if (y >= LINE_Y && y < LINE_Y + 6)
            line_paper[y - LINE_Y] = row[128];
        panel_put(0, y, row, 0);
    }
}

static uint8_t tile[32];

/* Writes tile[] as tile n. */
static void tile_write(uint8_t n)
{
    ZXN_WRITE_MMU3(PAGE_MAP);
    memcpy((uint8_t *)(DEFS + ((uint16_t)n << 5)), tile, 32);
}

/* 8 x 8 pixels of a picture as a tile. Row y of the tile is row from + y / step
 * of the picture, and clear outside `rows`. A colour is its place in base[]. */
static void tile_make(uint8_t n, const pic_t *p, uint16_t top, int8_t from, uint8_t step, uint8_t rows, uint8_t base)
{
    uint8_t y, x, c;
    int8_t r;
    const uint8_t *q;

    ZXN_WRITE_MMU2(p->page);
    for (y = 0; y < 8; ++y) {
        r = from + (int8_t)(step == 2 ? y >> 1 : y);
        q = (const uint8_t *)(WIN_A + p->off + (top + r) * 8);
        for (x = 0; x < 8; x += 2, q += 2) {
            c = 0;
            if (r >= 0 && r < (int8_t)rows) {
                if (q[0] != PIC_TRANSPARENT)
                    c = (uint8_t)(q[0] - base + 1) << 4;
                if (q[1] != PIC_TRANSPARENT)
                    c |= (uint8_t)(q[1] - base + 1) & 15;
            }
            tile[(uint8_t)(y << 2) + (x >> 1)] = c;
        }
    }
    tile_write(n);
}

/* A dark edge under and to the right of what is on tile[], for text over the
 * playfield. `above` is the last row of the tile over it. */
static uint8_t above[4];
static void tile_shade(uint8_t n)
{
    uint8_t y, x, i, c, dark, last[8], now[8];

    memset(last, 0, 8);
    for (i = 0; i < 4; ++i) {
        last[i << 1] = above[i] >> 4;
        last[(i << 1) + 1] = above[i] & 15;
    }
    for (y = 0; y < 32; y += 4) {
        for (i = 0; i < 4; ++i) {
            now[i << 1] = tile[y + i] >> 4;
            now[(i << 1) + 1] = tile[y + i] & 15;
        }
        for (x = 0; x < 8; ++x) {
            dark = last[x] | (x ? now[x - 1] | last[x - 1] : 0);
            c = now[x] ? now[x] : dark ? BLACK : 0;
            if (x & 1)
                tile[y + (x >> 1)] |= c;
            else
                tile[y + (x >> 1)] = c << 4;
        }
        memcpy(last, now, 8);
    }
    for (i = 0; i < 4; ++i)
        above[i] = (uint8_t)(last[i << 1] << 4) | last[(i << 1) + 1];
    tile_write(n);
}

/* First colours of the fonts, and how far other colours of the digits are. */
#define TEXT_BASE     85
#define LED_AMBER     8
#define LED_GREEN     (-32)

static void tiles_make(void)
{
    pic_t p;
    uint8_t i, y;

    memset(tile, 0, 32);
    tile_write(T_BLANK);
    picture_map(PIC_FONTS_DIGITS, &p);
    for (i = 0; i < 10; ++i) {
        tile_make(T_LED + (i << 1), &p, i * 15, 0, 1, 15, LED_BASE);
        tile_make(T_LED + 1 + (i << 1), &p, i * 15, 8, 1, 15, LED_BASE);
    }
    picture_map(PIC_FONTS_MAIN, &p);
    for (i = 0; i < GLYPHS; ++i) {
        memset(above, 0, 4);
        tile_make(T_SMALL + i, &p, i * 7, 0, 1, 7, TEXT_BASE);
        tile_shade(T_SMALL + i);
        memset(above, 0, 4);
        tile_make(T_TALL + (i << 1), &p, i * 7, 0, 2, 7, TEXT_BASE);
        tile_shade(T_TALL + (i << 1));
        tile_make(T_TALL + 1 + (i << 1), &p, i * 7, 4, 2, 7, TEXT_BASE);
        tile_shade(T_TALL + 1 + (i << 1));
    }
    for (i = 0; i < 9; ++i) {
        for (y = 0; y < 8; ++y) {
            /* a frame on both sides, and rows from the bottom */
            memset(tile + (y << 2), y >= 8 - i ? (y & 1 ? 0x33 : 0x44) : 0x22, 4);
            tile[y << 2] = (tile[y << 2] & 0x0F) | 0x10;
            tile[(y << 2) + 3] = (tile[(y << 2) + 3] & 0xF0) | 0x01;
        }
        tile_write(T_BAR + i);
    }
}

void *hud_init(void)
{
    pic_t p;
    uint8_t i;
    uint16_t bytes;
    static const uint16_t kept[4] = { PIC_FACES_NANCY, PIC_FACES_RAYMOND, PIC_FACES_TONY, PIC_FONTS_MINI };
    static uint8_t part[256];

    tiles_make();
    hud_wait();
    panel_make();
    /* what the radio needs, out of the common pictures */
    for (i = 0; i < 4; ++i) {
        picture_map(kept[i], &p);
        for (bytes = 0; bytes < p.w * p.h; bytes += 256) {
            ZXN_WRITE_MMU2(p.page);
            memcpy(part, (const uint8_t *)(WIN_A + p.off + bytes), 256);
            ZXN_WRITE_MMU3(PAGE_HUD);
            memcpy((uint8_t *)(i == 3 ? MINI - WIN_A + WIN_B : WIN_B + i * FACE_BYTES) + bytes, part, 256);
        }
    }
    return 0;
}

/* --- the tilemap -----------------------------------------------------------*/

static void map_open(void)
{
    ZXN_WRITE_MMU3(PAGE_MAP);
}

static void cells_clear(uint8_t row, uint8_t rows)
{
    map_open();
    memset(CELL(0, row), 0, (uint16_t)rows * (COLUMNS * 2));
}

/* One character. The map must be open. */
static void char_put(uint8_t col, uint8_t row, char c, uint8_t tall, uint8_t attr)
{
    uint8_t *cell = CELL(col, row);
    uint8_t g = glyph_of(c);

    if (tall) {
        cell[0] = g == 0xFF ? T_BLANK : T_TALL + (g << 1);
        cell[1] = attr;
        cell += COLUMNS * 2;
        cell[0] = g == 0xFF ? T_BLANK : T_TALL + 1 + (g << 1);
    } else {
        cell[0] = g == 0xFF ? T_BLANK : T_SMALL + g;
    }
    cell[1] = attr;
}

static void text_put(uint8_t col, uint8_t row, const char *s, uint8_t tall, uint8_t attr)
{
    map_open();
    for (; *s; ++s, ++col)
        char_put(col, row, *s, tall, attr);
}

/* A digit of the panel, or none when d is over 9. */
static void led_put(uint8_t col, uint8_t row, uint8_t d, uint8_t attr)
{
    uint8_t *cell = CELL(col, row);
    uint8_t t = d > 9 ? T_BLANK : T_LED + (d << 1);

    cell[0] = t;
    cell[1] = attr;
    cell[COLUMNS * 2] = t ? t + 1 : T_BLANK;
    cell[COLUMNS * 2 + 1] = attr;
}

/* n in `digits` digits, without leading zeros. */
static void number_put(uint8_t col, uint8_t row, uint16_t n, uint8_t digits, uint8_t attr)
{
    static const uint16_t powers[4] = { 1000, 100, 10, 1 };
    uint8_t i, d, any = 0;

    for (i = 4 - digits; i < 4; ++i, ++col) {
        d = 0;
        while (n >= powers[i]) {
            n -= powers[i];
            ++d;
        }
        any |= d | (uint8_t)(i == 3);
        led_put(col, row, any ? d : 0xFF, attr);
    }
}

/* --- text over the playfield -----------------------------------------------*/

/* The original's text, with PAGE 48 and 49 at WIN_A: what is at COMMON_BASE is
 * at the start of the window. */
#define COMMON_TEXT(a) ((const uint8_t *)((a) - COMMON_BASE + WIN_A))

#define TEXT_RESULTS    0x8C36
#define TEXT_SIGHTING   0x8C90
#define TEXT_PULL_OVER  0x8CB4
#define TEXT_GAME_OVER  0x8CD2
#define TEXT_TIME_UP    0x8CE5
#define TEXT_CONTINUE   0x8CF6

#define OVER_ROW      ROW_OF(PLAYFIELD_Y)
#define OVER_ROWS     17

static uint8_t arrest[128];             /* the stage's text for the arrest */
static uint8_t over_on, over_wait, over_line;
static const uint8_t *over_at;          /* in arrest[], or at WIN_A */
static uint8_t over_common;
static uint8_t row_time;                /* where CONTINUE has its countdown */
static uint8_t bar_shown;

static void common_open(void)
{
    ZXN_WRITE_MMU2(DATA_COMMON);
    ZXN_WRITE_MMU3(DATA_COMMON + 1);
}

static void over_clear(void)
{
    cells_clear(OVER_ROW, OVER_ROWS);
    over_on = 0;
    bar_shown = 0xFF;
}

static void over_begin(void)
{
    static const uint16_t from[] = { 0, TEXT_SIGHTING, TEXT_PULL_OVER, TEXT_TIME_UP, TEXT_CONTINUE, 0, TEXT_RESULTS, TEXT_GAME_OVER };

    over_clear();
    if (show == SHOW_NONE)
        return;
    over_common = show != SHOW_ARREST;
    if (over_common) {
        common_open();
        over_at = COMMON_TEXT(from[show]);
    } else {
        over_at = arrest;
    }
    over_wait = *over_at++;
    over_line = 0;
    over_on = 1;
}

/* The numbers that the original writes into its text. */
static void over_numbers(uint8_t col, uint8_t row, char *s)
{
    uint8_t i, n, digit;
    char *p = s;

    if (show == SHOW_SCORE) {
        if (over_line == 0) {
            for (; *p != ','; ++p)
                ;
            /* 100,000 a stage, or 10,000 on a retry */
            p[-3] = retries ? ' ' : '0' + stage;
            p[-2] = retries ? '0' + stage : '0';
        } else if (over_line == 1) {
            for (p += 4; *p != 'X'; ++p)
                ;
            n = clock_left;
            p[-3] = n > 9 ? '0' + (n >> 4) : ' ';
            p[-2] = '0' + (n & 15);
        } else {
            n = (uint8_t)strlen(s);
            digit = 0;
            for (i = 0; i < 8; ++i) {
                digit |= n = i & 1 ? score[3 - (i >> 1)] & 15 : score[3 - (i >> 1)] >> 4;
                s[strlen(s) - 8 + i] = digit ? '0' + n : ' ';
            }
        }
    } else if (show == SHOW_CONTINUE) {
        if (over_line == 4)
            row_time = row;
        if (over_line == 5)
            s[strlen(s) - 1] = '0' + credits;
    }
    (void)col;
}

/* Once a pass: the next line when its time has come. */
static void over_pass(void)
{
    static char text[33];
    uint8_t style, attr, n, col, row;
    uint16_t to;

    if (!over_on || --over_wait)
        return;
    if (over_common)
        common_open();
    over_wait = *over_at++;
    style = *over_at++;
    if (!style) {
        over_on = 0;
        if (!over_wait)
            over_clear();
        show_done = 1;
        return;
    }
    attr = *over_at++;
    to = *(const uint16_t *)over_at;            /* the original's back buffer */
    over_at += 4;
    for (n = 0; n < 32; ) {
        text[n++] = *over_at & 0x7F;
        if (*over_at++ & 0x80)
            break;
    }
    text[n] = 0;
    col = COL_OF((uint8_t)(to & 31) << 3);
    row = ROW_OF(PLAYFIELD_Y + (uint8_t)(((uint8_t)to & 0xE0) >> 1) + (uint8_t)((to >> 8) & 15) + 1);
    over_numbers(col, row, text);
    text_put(col, row, text, style == 3 || style == 5, attr & 1 ? A_TEXT2 : A_TEXT);
    ++over_line;
}

/* --- the radio -------------------------------------------------------------*/

#define RADIO_IDLE    0
#define RADIO_TALKS   1
#define RADIO_PAUSE   2
#define PAUSE_PASSES  10

static uint8_t radio;
static uint16_t radio_block;            /* the original's address of what is next */
static uint16_t radio_text;
static uint8_t radio_x, radio_wait;
static uint8_t face, face_row, face_y;  /* the face that appears, by rows */
#define FACE_NONE     4
#define FACE_ROWS     40

static uint8_t line_left;               /* rows of it to clear yet */

/* hud_draw does it, a row in each picture: a character comes a pass later. */
static void line_clear(void)
{
    line_left = 6;
    radio_x = 0;
}

static void line_row(void)
{
    if (line_left) {
        --line_left;
        panel_fill(LINE_X, LINE_Y + line_left, line_paper[line_left], 240);
    }
}

static uint8_t text_byte(uint16_t a)
{
    common_open();
    return *COMMON_TEXT(a);
}

static uint16_t text_word(uint16_t a)
{
    common_open();
    return *(const uint16_t *)COMMON_TEXT(a);
}

static void face_show(uint8_t n)
{
    if (n == face)
        return;
    face = n;
    face_row = 0;
    face_y = 0;
}

/* Starts a block: who speaks, then the texts. */
static void block_begin(void)
{
    uint8_t c = text_byte(radio_block++);

    while (c == 0xFC) {
        /* one of three blocks */
        c = random();
        c = c < 0x55 ? 0 : c < 0xAA ? 2 : 4;
        radio_block = text_word(radio_block + c);
        c = text_byte(radio_block++);
    }
    face_show(c ? c - 1 : 3);
}

/* The next text of the block, or its end. */
static void text_next(void)
{
    uint8_t c = text_byte(radio_block);

    line_clear();
    if (c == 0xFF) {
        radio = RADIO_IDLE;
        say_running = 0;
        face_show(FACE_NONE);
        return;
    }
    if (c == 0xFE) {
        radio_block = text_word(radio_block + 1);
        block_begin();
    }
    radio_text = text_word(radio_block);
    radio_block += 2;
    radio = RADIO_TALKS;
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

/* Once a pass: a character. */
static void radio_pass(void)
{
    uint8_t c;

    if (say_block) {
        radio_block = say_block;
        say_running = say_priority;
        say_block = 0;
        say_priority = 0;
        block_begin();
        text_next();
        return;
    }
    if (radio == RADIO_PAUSE) {
        if (!--radio_wait)
            text_next();
        return;
    }
    if (radio != RADIO_TALKS)
        return;
    while (line_left)
        line_row();
    c = text_byte(radio_text++);
    if (radio_x < LINE_CHARS) {
        ZXN_WRITE_MMU2(PAGE_HUD);
        glyph_put(LINE_X + radio_x * MINI_PITCH, LINE_Y, (const uint8_t *)(MINI + mini_of(c & 0x7F) * 48), 6);
        ++radio_x;
    }
    if (c & 0x80) {
        radio = RADIO_PAUSE;
        radio_wait = PAUSE_PASSES;
    }
}

/* Each picture: a few rows of the face that comes or goes, not in order. */
static void face_draw(void)
{
    uint8_t n, y;

    if (face_row >= FACE_ROWS)
        return;
    ZXN_WRITE_MMU2(PAGE_HUD);
    for (n = 4; n && face_row < FACE_ROWS; --n, ++face_row) {
        y = face_y;                                     /* each row once */
        face_y += 27;
        if (face_y >= FACE_ROWS)
            face_y -= FACE_ROWS;
        if (face == FACE_NONE)
            panel_fill(FACE_X, FACE_Y + y, 0, 32);
        else
            panel_put(FACE_X, FACE_Y + y, (const uint8_t *)(FACES + face * FACE_BYTES + (uint16_t)y * 32), 32);
    }
}

/* --- the panel -------------------------------------------------------------*/

static uint8_t gear_shown;
static uint8_t bonus_time;              /* passes that the bonus stays */

/* A word of the panel, in the main font, over the panel's own colour. */
static void word_put(uint8_t x, uint8_t y, const char *s)
{
    uint8_t row[8], r, k, g, c;
    const uint8_t *q;

    /* from the tiles: the common pictures can be gone */
    for (; *s; ++s, x += 8) {
        g = glyph_of(*s);
        for (r = 0; r < 7; ++r) {
            memset(row, panel_paper, 8);
            if (g != 0xFF) {
                map_open();
                q = (const uint8_t *)(DEFS + ((uint16_t)(T_SMALL + g) << 5) + (r << 2));
                for (k = 0; k < 8; k += 2, ++q) {
                    c = *q;
                    if (c >> 4 && c >> 4 != BLACK)
                        row[k] = (c >> 4) + TEXT_BASE - 1;
                    if (c & 15 && (c & 15) != BLACK)
                        row[k + 1] = (c & 15) + TEXT_BASE - 1;
                }
            }
            panel_put(x, y + r, row, 8);
        }
    }
}

static void bar_draw(void)
{
    uint8_t i, full = 0xFE, n;
    uint8_t *cell;

    if (sighted && caught < CAUGHT_WAIT)
        full = 4 + smashes * 3;
    if (full == bar_shown)
        return;
    bar_shown = full;
    map_open();
    cell = CELL(COL_OF(BAR_X), ROW_OF(PLAYFIELD_Y + BAR_Y) + 7);
    for (i = 0; i < 8; ++i, cell -= COLUMNS * 2) {
        if (full == 0xFE) {
            cell[0] = T_BLANK;
            continue;
        }
        n = full > 8 ? 8 : full;
        full -= n;
        cell[0] = T_BAR + n;
        cell[1] = A_BAR;
    }
}

void *hud_pass(void)
{
    uint8_t i, d, any;

    if (show_new) {
        show_new = 0;
        over_begin();
    }
    over_pass();
    if (over_on || show == SHOW_CONTINUE) {
        if (show == SHOW_CONTINUE && over_line > 4) {
            map_open();
            d = countdown >> 1;
            char_put(COL_OF(TIME_X), row_time, d > 9 ? '1' : ' ', 0, A_TEXT);
            char_put(COL_OF(TIME_X) + 1, row_time, d > 9 ? '0' : '0' + d, 0, A_TEXT);
        }
    }
    radio_pass();

    map_open();
    any = 0;
    for (i = 0; i < 8; ++i) {
        d = score[3 - (i >> 1)];
        d = i & 1 ? d & 15 : d >> 4;
        any |= d | (uint8_t)(i == 7);
        led_put(COL_OF(48) + i, ROW_OF(9), any ? d : 0xFF, A_BLUE);
    }
    led_put(COL_OF(120), ROW_OF(9), clock_left >> 4 ? clock_left >> 4 : 0xFF, A_AMBER);
    led_put(COL_OF(128), ROW_OF(9), clock_left & 15, A_AMBER);
    /* 82 hundredths of the speed */
    number_put(COL_OF(144), ROW_OF(9), (uint16_t)((speed * 41 + 25) / 50), 3, A_BLUE);
    number_put(COL_OF(136), ROW_OF(33), cars[0].dist, 4, A_GREEN);
    if (bonus_new) {
        bonus_new = 0;
        bonus_time = 8;
    }
    if (bonus_time) {
        --bonus_time;
        any = 0;
        for (i = 0; i < 6; ++i) {
            d = bonus[2 - (i >> 1)];
            d = i & 1 ? d & 15 : d >> 4;
            any |= d;
            char_put(COL_OF(56) + i, ROW_OF(25), any && bonus_time ? '0' + d : ' ', 0, bonus_time & 1 ? A_TEXT2 : A_TEXT);
        }
    }
    bar_draw();
    if (gear != gear_shown) {
        gear_shown = gear;
        word_put(112, 36, gear ? "HI" : "LO");
    }
    return 0;
}

/* Black from each side over the playfield and the panel. */
static void clips_set(uint8_t in)
{
    uint8_t i;

    ZXN_NEXTREG(REG_CLIP_WINDOW_CONTROL, 0x0F);
    ZXN_NEXTREGA(REG_CLIP_WINDOW_LAYER_2, in);
    ZXN_NEXTREGA(REG_CLIP_WINDOW_LAYER_2, 255 - in);
    ZXN_NEXTREG(REG_CLIP_WINDOW_LAYER_2, 0);
    ZXN_NEXTREG(REG_CLIP_WINDOW_LAYER_2, 191);
    ZXN_NEXTREGA(REG_CLIP_WINDOW_SPRITES, in);
    ZXN_NEXTREGA(REG_CLIP_WINDOW_SPRITES, 255 - in);
    ZXN_NEXTREG(REG_CLIP_WINDOW_SPRITES, PLAYFIELD_Y);
    ZXN_NEXTREG(REG_CLIP_WINDOW_SPRITES, 191);
    i = 16 + (in >> 1);
    ZXN_NEXTREGA(REG_CLIP_WINDOW_TILEMAP, i);
    ZXN_NEXTREGA(REG_CLIP_WINDOW_TILEMAP, 159 - i);
    ZXN_NEXTREG(REG_CLIP_WINDOW_TILEMAP, 0);
    ZXN_NEXTREG(REG_CLIP_WINDOW_TILEMAP, 255);
}

/* WORKAROUND(z88dk bank-static-local-init): a static inside its function, which
 * has zeros and not its bytes in the bank. */
static char stage_text[] = "STAGE 1";

/* While the stage loads: the stage's number on black. The caller hides the
 * sprites. */
void *hud_wait(void)
{
    ZXN_NEXTREG(REG_FALLBACK_COLOR, 0);
    clips_set(0);
    cells_clear(0, 32);
    colour_set(RPC_SELECT_TILEMAP_PALETTE_0, A_TEXT2 + 1, 0xD800);
    colour_set(RPC_SELECT_TILEMAP_PALETTE_0, A_TEXT2 + 2, 0xF800);
    colour_set(RPC_SELECT_TILEMAP_PALETTE_0, A_TEXT2 + 3, 0xFD00);
    colour_set(RPC_SELECT_TILEMAP_PALETTE_0, A_BAR + 1, 0xDA01);
    colour_set(RPC_SELECT_TILEMAP_PALETTE_0, A_BAR + 2, 0x4400);
    colour_set(RPC_SELECT_TILEMAP_PALETTE_0, A_BAR + 3, 0xE400);
    colour_set(RPC_SELECT_TILEMAP_PALETTE_0, A_BAR + 4, 0xF000);
    colour_set(RPC_SELECT_TILEMAP_PALETTE_0, A_TEXT + BLACK, 0);
    colour_set(RPC_SELECT_TILEMAP_PALETTE_0, A_TEXT2 + BLACK, 0);
    ZXN_NEXTREG(REG_TILEMAP_OFFSET_Y, 7);
    sp_tmap_transparency_set(0);
    ZXN_NEXTREGA(REG_TILEMAP_BASE_ADDRESS, (MAP - 0x4000) >> 8);
    ZXN_NEXTREGA(REG_TILE_DEFINITIONS_BASE_ADDRESS, (DEFS - 0x4000) >> 8);
    ZXN_NEXTREG(REG_TILEMAP_CONTROL, RTC_ENABLE_TILEMAP);

    stage_text[6] = '0' + stage;
    text_put(17, 15, stage_text, 1, A_TEXT2);
    /* Layer 2 is out of view while the load draws on it */
    ZXN_NEXTREG(REG_CLIP_WINDOW_CONTROL, 0x01);
    ZXN_NEXTREG(REG_CLIP_WINDOW_LAYER_2, 255);
    ZXN_NEXTREG(REG_CLIP_WINDOW_LAYER_2, 0);
    curtain = 0;
    return 0;
}

/* --- a stage ---------------------------------------------------------------*/

void *hud_stage(void)
{
    static uint8_t part[256];
    pic_t p;
    uint8_t i;
    uint16_t at, bytes, n;

    /* the target's face, which is before its colours in the stage's data */
    ZXN_WRITE_MMU2(DATA_STAGE);
    at = *(const uint16_t *)ORIG_STAGE(0x5CF0) - 160 - STAGE_BASE;
    memcpy(arrest, ORIG_STAGE(*(const uint16_t *)ORIG_STAGE(0x5D06)), sizeof(arrest));
    ZXN_WRITE_MMU2(PAGE_PICS);
    for (n = PICS_STAGE1; n < PIC_COUNT; ++n) {
        const pic_t *q = (const pic_t *)WIN_A + n;
        if (q->src == at && q->page >= PICTURES_STAGE && q->page < PICTURES_STAGE + 4 && q->w == 32 && q->h == 40) {
            memcpy(&p, q, sizeof(p));
            break;
        }
    }
    for (bytes = 0; bytes < FACE_BYTES; bytes += 256) {
        ZXN_WRITE_MMU2(p.page);
        memcpy(part, (const uint8_t *)(WIN_A + p.off + bytes), 256);
        ZXN_WRITE_MMU3(PAGE_HUD);
        memcpy((uint8_t *)(WIN_B + 3 * FACE_BYTES + bytes), part, 256);
    }

    /* the colours of the tilemap, from those of Layer 2 */
    for (i = 0; i < 3; ++i) {
        colour_set(RPC_SELECT_TILEMAP_PALETTE_0, A_BLUE + 1 + i, colour_get(LED_BASE + i));
        colour_set(RPC_SELECT_TILEMAP_PALETTE_0, A_AMBER + 1 + i, colour_get(LED_BASE + LED_AMBER + i));
        colour_set(RPC_SELECT_TILEMAP_PALETTE_0, A_GREEN + 1 + i, colour_get((uint8_t)(LED_BASE + LED_GREEN) + i));
        colour_set(RPC_SELECT_TILEMAP_PALETTE_0, A_TEXT + 1 + i, colour_get(TEXT_BASE + i));
    }
    for (i = 0; i < 2; ++i)
        ground_colour[i] = colour_get(COL_GROUND_A + i);
    front_colour = colour_get(COL_FRONT);
    walls = 0;
    for (i = 0; i < LIGHTS; ++i) {
        light_colour[i] = colour_get(light_from[i]);
        colour_set(RPC_SELECT_LAYER_2_PALETTE_0, light_to[i], light_colour[i]);
    }

    clips_set(0);
    cells_clear(0, 32);
    ZXN_NEXTREG(REG_FALLBACK_COLOR, 0);
    over_on = 0;
    bar_shown = 0xFF;
    radio = RADIO_IDLE;
    say_running = 0;
    say_priority = 0;
    face = FACE_NONE;
    face_row = 0;
    face_y = 0;
    bonus_time = 0;
    gear_shown = 0xFF;
    line_clear();
    while (line_left)
        line_row();
    word_put(48, 36, stage_text);
    return 0;
}

void *hud_words_clear(void)
{
    uint8_t r;

    for (r = 36; r < 43; ++r) {
        panel_fill(48, r, panel_paper, (sizeof(stage_text) - 1) * 8);
        panel_fill(112, r, panel_paper, 16);
    }
    return 0;
}

/* Each picture: what is spread over some of them. */
void *hud_draw(void)
{
    face_draw();
    line_row();
    return 0;
}

/* Five eighths of a colour. */
static uint16_t dim(uint16_t c)
{
    uint8_t high = (uint8_t)(c >> 8), r, g, b;

    r = ((high >> 5) * 5 + 4) >> 3;
    g = (((high >> 2) & 7) * 5 + 4) >> 3;
    b = (((uint8_t)(high << 1) & 6 | (uint8_t)c & 1) * 5 + 4) >> 3;
    return ((uint16_t)((uint8_t)(r << 5) | (g << 2) | (b >> 1)) << 8) | (b & 1);
}

/* WORKAROUND(z88dk bank-static-local-init): a static inside its function. */
static uint8_t lights_before = 2;

/* In a tunnel, the ground beside the road is wall. So are the blocks of its
 * front, which are still in Layer 2 at first (road_draw). */
static void ground_set(void)
{
    uint8_t i, now = in_tunnel;
    uint16_t c;

    if (now == walls)
        return;
    walls = now;
    c = colour_get(COL_WALL);
    for (i = 0; i < 2; ++i)
        colour_set(RPC_SELECT_LAYER_2_PALETTE_0, COL_GROUND_A + i, now ? c : ground_colour[i]);
    colour_set(RPC_SELECT_LAYER_2_PALETTE_0, COL_FRONT, now ? c : front_colour);
}

/* While the beam is out of the playfield, once a pass: the two lights take
 * turns during the chase. A bright one has twice the green and more red. */
void *hud_lights(void)
{
    uint8_t i, on, now = sighted ? passes & 1 : 2;
    uint16_t c;

    if (curtain) {
        clips_set(curtain - 1);
        if (curtain < 125)
            curtain += 4;
    }
    ground_set();
    if (now == lights_before)
        return 0;
    lights_before = now;
    for (i = 0; i < LIGHTS; ++i) {
        c = light_colour[i];
        on = now != 2 && (now ^ (uint8_t)(i > 2));
        if (on)
            c = i < 3 ? c | 0xE900 : c | 0x2B01;
        else if (now != 2)
            c = dim(c);
        colour_set(RPC_SELECT_LAYER_2_PALETTE_0, light_to[i], c);
    }
    return 0;
}

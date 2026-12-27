/* The tilemap and the panel, for hud.c in bank ghud and for the front. hud_init
 * makes the tiles. The tilemap is over everything else, and is moved up one row,
 * so that its cells are where the panel's digits are. */
#ifndef PANEL_H
#define PANEL_H

#include <stdint.h>

#define PAGE_MAP      11            /* the tilemap and its tiles */
#define MAP           0x6000
#define DEFS          0x6C00
#define COLUMNS       40
#define CELL(col, row) ((uint8_t *)MAP + (uint16_t)((row) * (COLUMNS * 2)) + ((col) << 1))
/* The cell of a pixel of the 256 x 192 screen. */
#define COL_OF(x)     (((x) >> 3) + 4)
#define ROW_OF(y)     (((y) + 39) >> 3)
#define PLAYFIELD_Y   64

/* tiles */
#define T_BLANK       0
#define T_LED         1             /* two for each digit */
#define T_SMALL       21            /* the original's main font */
#define GLYPHS        41
#define T_TALL        62            /* the same, twice as high: two for each */
#define T_BAR         144           /* a bar with 0 to 8 rows full */
#define T_FADE_TOP    158           /* the front's */
#define T_FADE        159

/* attributes: 16 colours each */
#define A_BLUE        0x00
#define A_AMBER       0x10
#define A_GREEN       0x20
#define A_TEXT        0x30
#define A_TEXT2       0x40
#define A_BAR         0x50
#define BLACK         15            /* of A_TEXT and A_TEXT2: the dark edge */

/* Layer 2 colours of the pictures: the first of the digits' three. The common
 * palette has yellow and green ones too. */
#define LED_BASE      101

/* The lights of the panel: their colours in the common palette, and the entries
 * that the engine gives them, which flash. */
#define LIGHTS        6
#define LIGHTS_FROM   { 34, 35, 38, 90, 91, 94 }

/* A character's place in the main font, 0xFF for a space. In main memory. */
uint8_t glyph_of(uint8_t c);

#endif

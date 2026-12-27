/* Banks gview, which draws, and gset, which makes what gview draws from. */
#ifndef VIEW_H
#define VIEW_H

#include <stddef.h>
#include <stdint.h>

/* --- in main memory (shared.c) ---------------------------------------------*/

/* 65536 / n, for n from 1; entry 1 is 65535. */
extern uint16_t recip[129];

/* The road's own pictures (roadrows.c) and what road.c looks up in them, for
 * the paved road and the dirt track. */
/* Five tables of 256 bytes from a multiple of 256: the page, the high byte of
 * the address, the column of the left edge, that of the right edge less 256,
 * and the width of the edge line. Row t of a surface is entry t + ROW_SURFACE * surface. */
extern uint8_t row_room[5 * 256 + 255];
extern uint8_t *row_table;
#define ROW_SURFACE   128
/* A road of a fork is half as wide. Its rows are 256 pixels, with the middle of
 * the road at column 128, and a row serves two t. n = t / 2 is entry n + 96, or
 * n + 192 from 32 on; the third table has its left edge, and the fourth one its
 * right edge. */
#define FORK_ENTRY(n) ((n) < 32 ? (n) + 96 : (n) + 192)
#define FORK_GROUND   0x0200        /* where they start in PAGE_GROUND */
#define FORK_BAND     13            /* from a row to the same one of the other
                                       band, in 256 bytes (roadrows.c) */
/* What things.c finds places for, and what it copies to the sprites. */
#define SPRITES       128
#define SEND_BYTES    7
#define NEED_BYTES    6
extern uint8_t need_room[SPRITES * NEED_BYTES];
extern uint8_t send_room[(SPRITES + 1) * SEND_BYTES];
extern uint8_t edge_in[ROAD_ROWS];              /* the edge line's width */

/* --- in page PAGE_TABLES ---------------------------------------------------*/

/* The distance scale: entry z * ZPARTS is for z segments ahead. */
#define ZPARTS        64
#define ZTABLE        (DEPTHS * ZPARTS)
#define BENDS         96            /* the original's; 32 is straight on */
#define HEIGHT_ONE    18886         /* height_at[ZPARTS]: one segment ahead */

/* What stands or drives on the road is hardware sprites. Bank gset draws each
 * thing at each size once and cuts it into 16 x 16 tiles, and leaves out the
 * empty ones. An image is a thing at one size: these three bytes, then its
 * tiles. Images are in page PAGE_IMAGES, at WIN_B for bank gview. */
typedef struct {
    uint8_t n;
    uint8_t w, h;                   /* pixels */
} image_t;
typedef struct {
    uint8_t place;                  /* tiles from the left, and from the ground
                                       in the high nibble */
    uint8_t page;
    uint8_t at;                     /* offset in the page / 128 */
    uint8_t slot;                   /* where it is in pattern RAM, or NO_SLOT */
} tile_t;
#define NO_SLOT       0xFF

/* A thing: images from the largest size it has. */
typedef struct {
    uint8_t palette;                /* attribute 2: its 16 colours in the high
                                       nibble; 0 for 8-bit tiles */
    uint8_t wide;                   /* bit 0: 8-bit tiles; bit 1: an image
                                       serves two sizes */
    uint8_t first;                  /* the size of its first image */
    uint8_t n;
    uint16_t image;                 /* entry in tables_t.images */
} thing_t;

/* Sizes go down in equal ratios. size_of[] has the size for twice the rows
 * from the horizon. SIZE_ONE is as large as the original's largest pictures,
 * which is right for a thing one segment ahead. */
#define SIZES_MAX     34
#define SCALE_ROWS    97

/* Things. MODEL_* (game.h) come first. */
#define THING_PUFF    MODELS            /* 6 */
#define THING_FIRE    (THING_PUFF + 6)  /* 6: two frames for three levels */
#define THING_CAR     (THING_FIRE + 6)  /* 9 frames */
#define THING_SHADOW  (THING_CAR + 9)   /* 3 */
#define THING_EXHAUST (THING_SHADOW + 3) /* 4 */
#define THING_OVERLAY (THING_EXHAUST + 4) /* 6 */
#define THING_DEBRIS  (THING_OVERLAY + 6) /* 4 */
#define THING_HERE    (THING_DEBRIS + 4)
#define THING_ARROW   (THING_HERE + 1)
#define THING_TURBO   (THING_ARROW + 1) /* 3 */
#define THING_FACE    (THING_TURBO + 3) /* 3: target, Tony, Raymond */
#define THING_ROADSIDE (THING_FACE + 3)
#define THING_BEAM    (THING_ROADSIDE + 16) /* 16 columns of the beam over the road */
#define THING_HELI    (THING_BEAM + 1)  /* 2 frames, then their shadows */
#define THING_BACKDROP (THING_HELI + 4) /* 80 pixels of it */
#define THINGS        (THING_BACKDROP + 1)
#define IMAGES        660

/* A roadside object of the original, ids from 1, for each side of the road. */
#define OBJECTS       10
typedef struct {
    uint8_t thing;                  /* 0 none */
    int8_t x;                       /* from the roadside, at SIZE_ONE */
    uint8_t w;
    uint8_t flip;
} object_t;

#define OVERLAYS      39
#define PATHS         4

typedef struct {
    /* project.c, which needs these two first */
    int16_t bend[BENDS];            /* vanishing points, 1/16 pixel */
    int16_t bend_by[BENDS];         /*   and from each to the next */
    uint16_t height[ZTABLE + 1];    /* rows from the horizon, 8.8 */
    uint16_t shrink[ZTABLE];        /* 1 - the next segment's / this one's */
    uint16_t shrink_near[ZPARTS];   /* the same from the bottom row */
    /* things.c and scene.c */
    uint8_t size_of[SCALE_ROWS * 2];
    thing_t things[THINGS];
    uint16_t images[IMAGES];        /* addresses at WIN_B */
    object_t objects[2][OBJECTS];
    /* player.c */
    uint8_t overlay[OVERLAYS][3];   /* row, x, picture * 4 */
    uint8_t debris_path[PATHS][3];  /* paths of the three pieces */
    uint8_t debris_way[5][19];      /* a counter, then 9 rows and xs */
} tables_t;
#define TB            ((tables_t *)WIN_B)     /* in bank gset */
#define TA            ((const tables_t *)WIN_A) /* in bank gview */
typedef char tables_fit[sizeof(tables_t) <= 8192 ? 1 : -1];
/* things.c has this place in its assembly. */
typedef char size_of_fit[offsetof(tables_t, size_of) == 5890 ? 1 : -1];

/* --- bank gset -------------------------------------------------------------*/

void distances_make(void);
void bends_make(void);

/* A picture of the importer. */
typedef struct {
    uint8_t page;
    uint16_t at;                    /* offset of its first row in the page */
    uint8_t w, h;
} picture_t;

/* Reading the original (scenery.c). These leave PAGE_TABLES at WIN_B. */
void orig_read(uint16_t at, void *to, uint8_t n);
uint16_t orig_word(uint16_t at);
void picture_find(uint16_t at, picture_t *im);
void picture_get(uint16_t n, picture_t *im);

void scenery_make(void);
void player_make(void);

/* Drawing on the hidden playfield (sprite.c). */
extern int16_t spr_x;               /* left edge */
extern int16_t spr_bottom;          /* the row under it */
extern uint8_t spr_w;               /* the size to draw */
extern uint8_t spr_h;
extern uint8_t spr_flip;            /* 1 sideways */
void sprite(const picture_t *im) __z88dk_fastcall;

/* Making things (tiles.c). thing_begin, then for each of thing_n sizes: draw
 * it with its left edge at x 0 and its foot on row 128, and image_cut. sizes
 * holds the rows from the horizon of each size, 8.8. */
extern uint16_t sizes[SIZES_MAX];
extern uint8_t size_one, size_count;
void tiles_begin(uint8_t step);
void thing_colours(const picture_t *im);
extern uint8_t thing_step;
void thing_make(uint8_t t, const picture_t *im, uint8_t n, uint8_t first, uint8_t count);
void thing_begin(uint8_t thing, uint8_t first, uint8_t n);
void image_cut(uint8_t w, uint8_t h);
void canvas_row(uint8_t y, uint8_t c);  /* 16 pixels of a row, from its left edge */
extern uint8_t tiles_full;          /* a page list or the index ran out */

/* 256 * b / a. */
uint16_t ratio(uint8_t a, uint8_t b) __preserves_regs(iyl,iyh) __z88dk_callee;

/* --- bank gview ------------------------------------------------------------*/

/* (a * b) >> 16, a signed. In main memory. */
int16_t mulhi(int16_t a, uint16_t b) __preserves_regs(iyl,iyh) __z88dk_callee;

/* A place in pixels, with a fraction. */
typedef struct {
    uint8_t part;
    int16_t x;
} fix_t;

/* The size of a thing against its size one segment ahead, 8.8, from its rows
 * from the horizon. */
#define SCALE(s)      ((uint16_t)mulhi((int16_t)(s), 888))

/* The playfield's rows 0 to 63, or 64 to 127, of the hidden Layer 2 at 0x0000,
 * for writes only. */
#define L2_UPPER      0x4B
#define L2_LOWER      0x8B
#define L2_OFF        0x02

/* The road's edges at each boundary, 1/16 pixel, from project.c in bank game.
 * proj_x is the right edge of four lanes. */
extern int16_t closed_left[DEPTHS + 1], closed_right[DEPTHS + 1]; /* with a lane
                                       closed, where kinds[] says so */
extern int16_t road_left[DEPTHS + 1], road_middle[DEPTHS + 1]; /* of four lanes */
/* The inner edges of the roads of a fork, which have two lanes each. That of the
 * left one is the middle of its four lanes. */
#define gore_left     road_middle
extern int16_t gore_right[DEPTHS + 1];

/* The kind of row of each segment. */
#define ROW_WHOLE     0
#define ROW_RIGHT     1             /* a lane closed on the right */
#define ROW_LEFT      2
#define ROW_CLOSED    3             /* on both sides */
#define ROW_FORK      4
#define ROW_JOINED    7             /* a fork, where its roads still touch */
#define ROW_WINDOW    6             /* a road beyond the end of a tunnel: only what
                                       is in the opening */
#define ROW_ROADS     5             /* a fork, with the pictures of its two roads */
extern uint8_t kinds[DEPTHS];

void road_draw(void);
void backdrop_place(void);
extern uint8_t back_solid;          /* rows at its foot with no sky in them */
uint8_t backdrop_put(uint8_t x) __z88dk_fastcall __preserves_regs(iyl,iyh);

/* Placing sprites (things.c): things_begin, then what is nearest first. */
extern int16_t thing_x;             /* left edge */
extern int16_t thing_y;             /* the row under it */
extern uint8_t thing_clip;          /* no rows from here down, 0 to 128 */
extern uint8_t thing_flip;          /* THING_* below */
#define FLIP_SIDEWAYS 0x08          /* attribute 2 */
#define FLIP_OVER     0x04
void things_begin(void);
void thing_put(uint8_t thing, uint8_t size) __preserves_regs(iyl,iyh) __z88dk_callee;
void beside_put(uint8_t d, uint8_t i) __preserves_regs(iyl,iyh) __z88dk_callee;
/* The edges at each boundary that beside_put puts the objects at, in 1/16
 * pixels. beside_lefts is 0 for the left edge of four lanes. */
extern const int16_t *beside_rights, *beside_lefts;
extern uint8_t beside_up;           /* rows to lift them */

/* The beam over the road, on the supports that are object SUPPORT: from the
 * middle of one to that of the other. */
#define SUPPORT       2
extern uint8_t beams;               /* the stage has them */

/* The beam from the middle of the left support to that of the right one, at
 * boundary d. beside_put has just placed the supports. */
void overhead(uint8_t d) __z88dk_fastcall __preserves_regs(iyl,iyh);
extern uint8_t sprite_n;            /* placed so far */

void things_end(void);

/* The size for a thing s rows from the horizon, 8.8. */
#define SIZE_AT(s)    (TA->size_of[(s) >> 7])

void scene_place(void);
void player_place(void);
void target_place(uint16_t s);

#endif

/* The engine: what its banks and main memory share. AGENTS.md has the files.
 *
 *     main memory   the loop, the interrupts and the sound
 *     bank game     the rules: road reader, player's car, traffic, target,
 *                   clock, score
 *     bank gview    the playfield: projection, road, sprites, the scene
 *     bank ghud     the panel, the messages, the tune, and the pictures of the
 *                   road
 *     bank gset     what a stage needs made before it starts
 *
 * A stage is data. stage_begin takes a stage number, and everything that
 * differs between stages comes from the loaded data of that stage.
 *
 * Time. The original does its work once a pass, about ten times a second, and
 * its rates are per pass. Here a step is one fiftieth of a second and a pass
 * is PASS_STEPS steps. Decisions are made once a pass. Movement is spread over
 * the steps of the pass so that the sum is that of the original.
 *
 * Distance is in segments of road, as in the original, with 256 parts to a
 * segment. x is in pixels of the playfield, 0 to 255, and y in rows of the
 * playfield, 0 to 127.
 */
#ifndef GAME_H
#define GAME_H

#include <stdint.h>

#include "chq.h"
#include "disk/disk.h"

/* --- memory: physical 8K pages, besides those of disk.h --------------------
 *
 * The program needs a 2 MB Next, with pages to 223. Pages 128 to 223 are free. */

#define BANK_GSET     13        /* pages 26 and 27 */
#define L2_BACK       16        /* 16K bank: pages 32 to 37, the second Layer 2 */
#define BANK_GHUD     19
#define BANK_GAME     22
#define BANK_GVIEW    23
#define PAGE_TABLES   43        /* what bank gset makes for bank gview (view.h) */
#define PAGE_IMAGES   24        /* the images and their tiles (view.h) */
#define PAGE_HUD      14        /* the pictures that bank ghud uses */
#define PAGE_SOUND    30        /* the effects and drums, as samples */
#define TILE_PAGES    { 96, 97, 98, 99, 100, 101, 102, 103, 104, 105, 106, 107, 108, 109, 110, \
                        111, 112, 113, 114, 115, 116, 117, 118, 119, 120, 121, 122, 123, 124 }
                                /* the sprite tiles of the stage */
#define PAGE_ROAD     76        /* to 87: road rows, 512 pixels each */
#define PAGE_DIRT     88        /* to 93: the same for a dirt track */
#define PAGE_GROUND   94        /* rows of ground, 256 pixels each */
#define PAGES_FORK    { 125, 126, PAGE_GROUND, 127 }
                                /* Rows of the roads of a fork. Those in
                                   PAGE_GROUND are in its free part. */
#define PAGE_BACKDROP 95        /* the backdrop, repeated sideways */

/* Data windows. MMU0 and MMU1 keep the ROM: writes there go to Layer 2. */
#define WIN_A         0x4000    /* MMU2 */
#define WIN_B         0x6000    /* MMU3 */

/* The rules run with the stage's data at WIN_A and the end of the common
 * data at WIN_B. An address of the original becomes a pointer: */
#define COMMON_BASE   0x76F0U
#define STAGE_BASE    0x5C00U
#define ORIG_STAGE(a)   ((const uint8_t *)((a) - STAGE_BASE + WIN_A))
#define ORIG_COMMON(a)  ((const uint8_t *)((a) - COMMON_BASE))
#define COMMON_AT(dat)  ((const uint8_t *)(WIN_B + DAT_OFS(dat)))
#define PAGE_COMMON_TOP (DATA_COMMON + 3)

/* --- palette ---------------------------------------------------------------*/

#define COL_SKY       224       /* the copper changes it down the screen */
#define COL_LIGHTS    { 225, 226, 38, 252, 253, 94 }   /* of the panel */
#define COL_WALL      254       /* in a tunnel */
#define COL_FRONT     255       /* of a tunnel */
#define COL_ASPHALT   228
#define COL_GROUND_A  236       /* the bands along the road */
#define COL_GROUND_B  237
#define COL_OUT_A     238       /* the same two, from inside a tunnel */
#define COL_OUT_B     239
#define COL_RED       244       /* near, far */
#define COL_WHITE     246       /* near, far */
#define COL_DIRT_A    248       /* near, far */
#define COL_DIRT_B    250

/* --- time ------------------------------------------------------------------*/

#define PASS_STEPS    5
#define STEPS_SECOND  50

/* --- input -----------------------------------------------------------------*/

#define IN_RIGHT      0x01
#define IN_LEFT       0x02
#define IN_BRAKE      0x04
#define IN_GAS        0x08
#define IN_GEAR       0x10
#define IN_TURBO      0x20
#define IN_PAUSE      0x40
#define IN_QUIT       0x80

/* --- the road --------------------------------------------------------------*/

#define RING          32
#define RING_MASK     (RING - 1)
#define DEPTHS        21        /* boundaries drawn, after the near edge */
#define ROAD_ROWS     96        /* rows of the playfield that road can fill */
#define ROAD_TOP      32        /* the first of them */
#define ROAD_WIDTH    295       /* four lanes at the bottom row */

/* Lane bytes of the ring, as the original stores them. */
#define LANE_EDGE     0x03      /* 0 four lanes; else the left edge + 1 */
#define LANE_HALF1    0x04      /* first segment of a change of width */
#define LANE_HALF2    0x08      /* second segment */
#define LANE_TOWARDS  0x10
#define LANE_RIGHT    0x20      /* the change is on the right */
#define LANE_SPECIAL  0x40      /* tunnel, dirt track or fork */
#define LANE_THREE    0x80
#define LANE_FORK     0xE1

/* The tunnel (tunnel.c). Beyond boundary tunnel_end only what is between
 * tunnel_left and tunnel_right shows. */
extern uint8_t tunnel_near;         /* segments until none of it is in the ring;
                                       tunnel_find need not run when it is 0 */
extern uint8_t in_tunnel;
extern uint8_t tunnel_end;          /* 0 when no end of a tunnel is in view */
extern int16_t tunnel_left, tunnel_right;
extern uint8_t tunnel_low;          /* no road beyond the end over this row */
extern uint8_t tunnel_high;         /* the top row of the front */
extern uint8_t tunnel_fresh;        /* the road drew over the front */
/* Rows in PAGE_GROUND. In a tunnel, the ground has the wall's colour, and the
 * ground outside is these two, one for each band. Outside, the second one is
 * wall. */
#define OUT_ROWS      0x1D00
#define WALL_ROW      0x1E00
#define SKY_ROW       0x1F00
#define FRONT_ROWS    0x0E00        /* four rows of the front in PAGE_SOUND */

/* The road in front of the car: entry (ring_at + n) is the segment n ahead. */
extern uint8_t ring_at;
extern int8_t ring_curve[RING];     /* twice the signed value; right is + */
extern int8_t ring_slope[RING];     /* down is + */
extern uint8_t ring_lanes[RING];
extern uint8_t ring_right[RING];
extern uint8_t ring_left[RING];
extern uint8_t ring_hazard[RING];
extern uint8_t road_frac;           /* position in the first segment */
extern int16_t road_pos;            /* right edge of the road, 1/32 pixel */

extern uint8_t fork_seen;           /* a fork is in the ring */
extern uint8_t fork_depth;          /* segments to it */
extern uint8_t fork_started;
extern uint8_t fork_right;          /* the branch taken */
extern int16_t fork_gap;            /* pixels between the two roads */
extern uint8_t fork_half;           /* 0 or 1: odd segments since it grew */

/* The projection, by project() in bank gview. Entry 0 is the near edge, and
 * entry n the start of segment n. */
extern int16_t proj_y[DEPTHS + 1];      /* row */
extern int16_t proj_clip[DEPTHS + 1];   /* lowest row not behind a hill */
extern uint16_t proj_s[DEPTHS + 1];     /* rows from the horizon on flat road, 8.8 */
extern int16_t proj_x[DEPTHS + 1];      /* right edge of four lanes, 1/16 pixel */
extern int16_t proj_x2[DEPTHS + 1];     /* the same of the right road of a fork */
extern int16_t proj_w[DEPTHS + 1];      /* width of four lanes, 1/16 pixel */
extern int16_t proj_left[DEPTHS + 1];   /* the edges of the lanes in use, */
extern int16_t proj_right[DEPTHS + 1];  /*   pixels */
extern int16_t proj_gore_l;             /* inner edges of the two roads of a */
extern int16_t proj_gore_r;             /*   fork at boundary 1, pixels */

/* --- cars and obstacles on the road ----------------------------------------*/

#define CARS          6             /* car 0 is the target */

#define KIND_TARGET   0xFF
#define KIND_TRAFFIC  0x80
#define KIND_WHOLE    0             /* obstacle, not hit yet */
#define KIND_AT_REST  1             /* obstacle, after a hit */
#define KIND_HIT      2             /* obstacle, moving */

typedef struct {
    uint8_t used;
    uint8_t kind;           /* KIND_* */
    uint16_t dist;          /* segments ahead */
    uint8_t part;           /* parts of a segment nearer than that */
    uint8_t across;         /* place on four lanes, 0 to 255 */
    uint8_t to_across;      /* where it is going */
    uint8_t slide;          /* how far it moves in a step */
    uint8_t lane;           /* 1 to 4 */
    uint8_t to_lane;
    uint8_t hit;            /* what touched() found, or the pause after it */
    uint8_t width;          /* for touched() */
    uint8_t model;          /* MODEL_* */
    uint16_t rate;          /* parts of a segment a pass, away from the car */
    uint16_t rate_step;     /* rate / PASS_STEPS */
    uint8_t rate_over;      /* rate % PASS_STEPS */
    uint8_t wobble;         /* rows up from the road */
    uint8_t wobble_at;
    uint8_t wobble_left;
    uint8_t upside_down;
    int16_t x;              /* by project(): left edge and row; */
    int16_t y;              /*   seen is 0 when it is not in view */
    uint16_t s;             /*   and its rows from the horizon, as proj_s */
    uint8_t seen;
} car_t;

extern car_t cars[CARS];

/* Pictures of what stands or drives on the road, by size (gview/scene.c). */
#define MODEL_TARGET  0
#define MODEL_TRAFFIC 1             /* to 4 */
#define MODEL_LIGHT   5             /* obstacles */
#define MODEL_HEAVY   6
#define MODEL_STONE   7
#define MODEL_DUST    8
#define MODELS        9

typedef struct {
    uint8_t model;                  /* 0 is none */
    uint8_t across;
} speck_t;
extern speck_t specks[RING];        /* on a dirt track, by ring entry */
extern uint8_t specks_out;

/* --- the player's car ------------------------------------------------------*/

extern uint16_t speed;              /* parts of a segment a pass, to 511 */
extern uint8_t gear;                /* 0 low, 1 high */
extern uint8_t turbos;
extern uint8_t turbo_time;          /* passes */
extern uint8_t off_road;            /* wheels: 0, 1 one side, 2 both */
extern uint8_t lean;                /* 0 straight, 1 turning, 2 hard */
extern uint8_t lean_left;           /* 1 when the frame is mirrored */
extern uint8_t pitch;               /* 0 level, 3 up, 6 down */
extern int8_t jump_rows;            /* the car's height above its place */
extern uint8_t jump_time;
extern uint8_t skid;                /* the tyres slide */
extern uint8_t smoke;
extern uint8_t crashed;
extern uint8_t crash_burst;         /* passes; crash_side is 1 or 2 */
extern uint8_t crash_side;
extern uint8_t bounce;              /* off the road, one side */
extern uint8_t car_up;              /* rows, when it parks before the target */
extern uint8_t beacon;              /* 0 none, 1 being fitted, 2 on */
extern uint8_t beacon_frame;
extern uint8_t hand;                /* the stop sign out of the window */

/* --- the stage's play ------------------------------------------------------*/

extern uint8_t stage;               /* 1 to 5 */
extern uint8_t input;               /* IN_*, after the mask */
extern uint8_t input_raw;           /* IN_*, held now */
extern uint8_t input_mask;
extern uint8_t input_tapped;        /* went down since the last pass */

extern uint8_t sighted;             /* the chase is on */
extern uint8_t smashes;
extern uint8_t smash_level;         /* 0 to 6 */
extern uint8_t debris;              /* passes left; debris_kind is 0 to 3 */
extern uint8_t debris_kind;

#define CAUGHT_NO       0
#define CAUGHT_STOPPING 1
#define CAUGHT_PARKING  2
#define CAUGHT_WAIT     3
#define CAUGHT_ARREST   4
#define CAUGHT_SCORE    5
#define CAUGHT_FADE     6
#define CAUGHT_DONE     7
extern uint8_t caught;

extern uint8_t clock_left;          /* BCD seconds of the game's clock */
extern uint8_t clock_part;          /* passes to the next one */
#define CLOCK_RUNS      0
#define CLOCK_COASTING  1           /* it is at 0 and the car still rolls */
#define CLOCK_STOPPED   2
#define CLOCK_ASKING    3           /* continue? */
#define CLOCK_GONE      4
extern uint8_t clock_state;
extern uint8_t countdown;           /* half seconds */
extern uint8_t credits;
extern uint8_t retries;

extern uint8_t score[4];            /* BCD, lowest first */
extern uint8_t bonus[3];            /* the last one, BCD, lowest first */
extern uint8_t bonus_new;
extern uint8_t overtakes;           /* cars passed since the last pass */
extern uint8_t overtake_bonus;      /* BCD hundreds */

extern uint8_t arrow;               /* 0 none, 1 left, 2 right */
extern uint8_t arrow_branch;        /* the right branch at the fork: 1, 2 */
extern uint8_t no_traffic;

/* The helicopter (helicopter.c), HELI_DEPTH segments ahead. */
#define HELI_NONE     0
#define HELI_LEAVES   1
#define HELI_HERE     2
#define HELI_DEPTH    3
extern uint8_t helicopter;
extern int16_t heli_x;              /* the cabin's left edge, 1/32 pixel */
extern uint8_t heli_y;              /* rows from the bottom to its foot */
extern uint8_t segments_read;       /* in this pass, 0 to 2 */
extern uint8_t on_dirt;

extern uint8_t backdrop_x;          /* 0 to 79 */
extern int16_t backdrop_y;          /* rows from the bottom, 8.8 */

extern uint8_t step_in_pass;        /* 0 to PASS_STEPS - 1 */
extern uint8_t passes;              /* counts them */

#define END_NONE        0
#define END_CAUGHT      1
#define END_OVER        2
#define END_QUIT        3
extern uint8_t stage_end;

/* --- what the rules ask for ------------------------------------------------*/

/* Radio messages. A block of the original's radio text, and its priority: a
 * message replaces one that runs only when its priority is higher. */
#define SAY_FROM_STAGE  0x8000      /* added to an address in the stage */
void say(uint16_t block, uint8_t priority);
extern uint16_t say_block;          /* 0 when there is none waiting */
extern uint8_t say_priority;
extern uint8_t say_running;         /* priority of the one that runs */

/* Text over the playfield. */
#define SHOW_NONE       0
#define SHOW_SIGHTING   1
#define SHOW_PULL_OVER  2
#define SHOW_TIME_UP    3
#define SHOW_CONTINUE   4
#define SHOW_ARREST     5
#define SHOW_SCORE      6
#define SHOW_GAME_OVER  7
extern uint8_t show;                /* SHOW_*, a change starts it */
extern uint8_t show_new;
extern uint8_t show_done;           /* it has run its time */
extern uint8_t curtain;             /* pixels of black from each side */

/* Sound effects, by the original's numbers. The lowest priority number wins. */
#define FX_SQUEAL     1
#define FX_LANDING    2
#define FX_CRASH_CAR  3
#define FX_CRASH      4
#define FX_OBSTACLE   5
#define FX_WALL       6
#define FX_PASSING    7
#define FX_BIP        8
#define FX_BOW        9
void fx(uint8_t n, uint8_t priority);
extern uint8_t fx_next;
extern uint8_t fx_priority;

#define SPEECH_GIDDY_UP   1
#define SPEECH_LETS_GO    2
#define SPEECH_HOLD_ON    3
#define SPEECH_TIMES_UP   4
#define SPEECH_NOISE      5
extern uint8_t speech_next;         /* SPEECH_* to start; 0 none */
extern uint8_t siren;
extern uint8_t tune;                /* the arrest tune plays */

/* --- calls, all with sp_far16 ----------------------------------------------*/

/* Bank game. */
void *stage_begin(void);            /* the stage's start, with its data loaded */
void *project_run(void);
void *closed_find(void);            /* the kinds of rows; draw() calls it */
void *tunnel_find(void);            /* after project() */
void *tunnel_draw(void);            /* over the road */
void *keys(void);                   /* only reads the controls */
void *step(void);                   /* one fiftieth of a second */
void *pass(void);                   /* after the last step of a pass, and a
                                       project() of where things are now */

/* Bank gset. */
void *view_init(void);              /* once: tables, palette, road rows */
void *view_stage(void);             /* the stage's pictures; not 0 when they do
                                       not fit, for a greater view_step */
extern uint8_t view_step;           /* hundredths from one size to the next */

/* Bank gview. */
void *project(void);                /* project_run */
void *draw(void);                   /* the road on the hidden Layer 2, and which
                                       sprites are on it */
void *sprites_send(void);           /* once the beam has left the playfield */
void *sprites_reset(void);          /* after view_stage */
void *road_reset(void);

/* Bank ghud. */
void *hud_init(void);
void *hud_wait(void);               /* a black screen for the load */
void *hud_stage(void);
void *hud_words_clear(void);        /* the stage and the gear, for the front */
void *hud_pass(void);
void *hud_draw(void);               /* each picture */
void *road_rows_make(void);         /* once: the pictures of the road */
void *effects_make(void);           /* once: the samples in PAGE_SOUND */
void *tune_start(void);             /* tune_number, with its data at WIN_A */
void *tune_frame(void);             /* 0 when it has ended */
void *hud_lights(void);             /* while the beam is out of the playfield */

/* Main memory. */
uint8_t random(void);
void rate_set(car_t *c, uint16_t rate);

/* The whole program after the start-up; it does not return. It calls the front
 * (front.h) from here in main memory, with interrupts off, and
 *   - the palette, the tiles and the data of the last stage still there: only
 *     briefing_run loads a stage's data;
 *   - the car's sprites and the last picture still shown, or black after an
 *     arrest;
 *   - score, stage and retries as the player left them.
 * After briefing_run, stage_load needs the common data and the stage's, and
 * makes everything else again. */
void game_run(void);

#endif

/* Inside the front: main memory (front.c, fade.c, drive.c) and bank front. */
#ifndef FRONT_INSIDE_H
#define FRONT_INSIDE_H

#include <stdint.h>

#include "chq.h"
#include "game/game.h"
#include "game/panel.h"
#include "game/sound.h"
#include "front/front.h"

/* --- main memory -----------------------------------------------------------*/

#define PAGE_SYSTEM   10            /* what file calls need at 0x4000 */

/* Frames, and fiftieths of a second, which are fewer at 60 Hz. */
extern volatile uint8_t front_frames;
extern volatile uint8_t front_steps;

#define MUSIC_NONE    0
#define MUSIC_TUNE    1             /* the engine's player, after tune_start */
#define MUSIC_DRUMS   2             /* chips.c, after drums_start */
extern volatile uint8_t front_music;
extern volatile uint8_t front_sound;    /* the sound runs in the interrupt */

/* What a call into the bank gets and returns. */
extern uint8_t front_arg;
#define TITLE_ENDED   0
#define TITLE_START   1             /* the player starts a game */
#define TITLE_MENU    2             /* the choice of controls */

extern uint8_t scene_bits;          /* which of the title's scenes is next */

void files_map(void);               /* the pages for a load, interrupts off */
void playfield_show(uint8_t on);    /* Layer 2 under the panel */
void playfield_clear(uint8_t page); /* of the Layer 2 from this page */
void sprites_hide(void);
void cells_clear(void);
uint16_t video_line(void);
void colour_copy(uint8_t from, uint8_t select, uint8_t to);     /* from Layer 2's */

/* The engine gives the two lights of the panel palette entries of its own,
 * which these screens' palettes use for other things. */
extern const uint8_t light_own[LIGHTS];
extern const uint8_t light_engine[LIGHTS];
void panel_score(void);             /* `score` on the panel */
void lights_rest(void);             /* the engine's entries, not flashing */

/* fade.c: the original's fades, black patterns over the playfield. fade_pass
 * goes on by one pattern, once a pass, and returns 0 when none was left. */
void fade_begin(uint8_t out);
uint8_t fade_pass(void);

/* drive.c */
#define DRIVE_ATTRACT 0
#define DRIVE_ESCAPE  1
uint8_t drive(uint8_t kind);        /* TITLE_* */

/* --- bank front, all with sp_far16 -----------------------------------------*/

void *screens_reset(void);          /* before the first screen of a call: the
                                       variables that no screen sets itself */
void *title_show(void);             /* front_arg: TITLE_MENU starts in the menu */
void *briefing_show(void);          /* front_arg is the stage */
void *ending_show(void);
void *scores_show(void);            /* front_arg is the stage, 6 when all are done */
void *drums_frame(void);            /* in the interrupt; 0 when they have ended */

/* The original's table of the best scores is in the title's data, and stays
 * there. A row has its rank first. */
#define SCORE_ROWS    0xC403U
#define SCORE_STRIDE  33

/* screen.c. The bank draws on the Layer 2 that is shown. */
extern uint8_t screen;              /* its first page */
extern uint8_t data_page;           /* the region that orig() reads, */
extern uint16_t data_base;          /*   and its first address */
uint8_t orig(uint16_t a);           /* a byte of the original; from 0x76F0 on it
                                       is the common data unless the region is
                                       the title's */
uint16_t data_word(uint16_t a);
void step_wait(void);               /* the next fiftieth of a second */
void steps_wait(uint8_t n);
void sprites_show(void);

typedef struct {
    uint8_t page;
    uint16_t off;
    uint8_t w, h;
} shape_t;
void shape_get(uint16_t n, shape_t *s);
void shape_put(const shape_t *s, uint8_t x, uint8_t y, uint16_t from, uint8_t rows);
void row_put(uint8_t x, uint8_t y, const uint8_t *from, uint8_t w);
void box_fill(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t colour);

/* Text in the main font, in three shades of a Spectrum colour, 1 to 7.
 * text_shades has the shades of each one. NO_PAPER leaves what is behind. */
#define NO_PAPER      PIC_TRANSPARENT
extern const uint8_t (*text_shades)[3];
extern const uint8_t shades_bright[8][3];
extern uint8_t text_paper;
void char_put(uint8_t x, uint8_t y, uint8_t c, uint8_t tall, uint8_t ink);
/* One string of the original's positioned text, or all of them to the 0. */
uint16_t text_one(uint16_t a);
void text_all(uint16_t a);

void screen_begin(void);            /* the panel with its own colours */
void screen_end(void);              /* and as the engine has it */

/* The radio: a face and a line of text on the panel. */
extern uint8_t radio_on;            /* 0 when it is silent */
void radio_start(uint16_t block);
void radio_stop(void);
void radio_pass(void);

/* ending.c */
extern uint8_t shot_turn;           /* the picture that fades next */

/* chips.c */
void sound_open(void);              /* the copper's list, and the sound on */
void sound_close(void);
void music_play(uint8_t tune);
void drums_play(uint8_t ending);    /* 0: the title's last drums */
void ending_clips(uint8_t on);

#endif

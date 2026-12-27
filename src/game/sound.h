/* The sound, in main memory. The first AY chip has the engine and the siren
 * and the second one the tune. Speech, effects and drums are samples on one
 * DAC. The copper writes a sample to the DAC on every second video line, so
 * the samples keep their time whatever the CPU does; the frame interrupt puts
 * the next frame's samples in the copper's list. */
#ifndef SOUND_H
#define SOUND_H

#include <stdint.h>

/* The samples: 4 bits, high nibble first, with the levels of an AY volume. A
 * clip is a whole number of frames. */
#define CLIP_SPEECH   0             /* and SPEECH_* */
#define CLIP_FX       5             /* and FX_* */
#define CLIP_DRUMS    15            /* and the drum's number, 0 to 2 */
#define CLIPS         18
#define SAMPLE_REST   9             /* the level that is silence */
typedef struct {
    uint8_t page;
    uint16_t at;                    /* offset in the page */
    uint8_t frames;                 /* 0 when there is none */
} clip_t;
extern clip_t clips[CLIPS];

/* The copper's list has a WAIT and a MOVE for each sample, with the sky's
 * colours between them. A run is samples one after the other. The first run is
 * the one that the beam comes to after the frame interrupt. gset/viewset.c
 * makes the list and the runs. */
#define SOUND_RUNS    20
typedef struct {
    uint8_t high, low;              /* the copper address of its first sample */
    uint8_t pairs;
} run_t;
extern run_t sound_runs[SOUND_RUNS];
extern uint8_t sound_run_n;
extern uint8_t frame_bytes;         /* of samples: 78 at 50 Hz, 65 at 60 */
extern uint16_t tick_line;          /* the video line of the frame interrupt */
extern uint16_t frame_lines;
#define SAMPLE_REG    0x2D          /* NextReg: DACs A and D */
#define SAMPLE_REST_DAC 0x80
#define SOUND_AHEAD   10            /* lines from the interrupt to the first
                                       sample that it puts in the list */

/* The three AY chips are behind the same ports; these select one. */
__sfr __banked __at 0xFFFD IO_AY_REG;
__sfr __banked __at 0xBFFD IO_AY_VALUE;
#define AY_CHIP1      0xFF
#define AY_CHIP2      0xFE

#define TUNE_ARREST   1
extern uint8_t tune_number;
extern uint8_t drum_next;           /* a byte of the drum stream, or 0 */

void sound_init(void);
void sound_start(void);             /* a stage starts */
void sound_frame(void);             /* in the frame interrupt */
void sound_quiet(void);
void sound_hold(uint8_t on);        /* for a pause */

#endif

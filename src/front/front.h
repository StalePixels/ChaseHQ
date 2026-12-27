/* The front: every screen that is not driving.
 *
 *     title_run()          the title, its attract mode, the choice of controls
 *     briefing_run(stage)  the monitoring screen before a stage
 *     gameover_run(score)  the target gets away, then the high scores
 *     ending_run(score)    the end screen, then the high scores
 *
 * All four are in main memory and are called from main memory.
 *
 * What they need at entry:
 *   - the start-up of game_run up to sp_irq_im2_on: the common data, the
 *     speech and the title's data loaded once, hud_init, view_init,
 *     effects_make, sound_init, frame_lines, frame_bytes and tick_line set, and
 *     the frame interrupt on.
 *   - the panel in rows 0 to 63 of both Layer 2 buffers, as hud_init draws it.
 *   - gameover_run also needs the stage that has just been played, with its
 *     tiles and its data as stage_load leaves them. It drives it once more.
 *   - ending_run and gameover_run read retries, and gameover_run reads stage,
 *     for the high score table.
 *
 * What they use: the frame interrupt, which gets a handler of their own while
 * they run; both AY chips, the copper and the DAC, through sound.c; all
 * sprites, their patterns and their palette; the playfield of both Layer 2
 * buffers; the tilemap's cells and tiles 158 and 159. title_run runs the
 * engine for its attract drive, on `stage`, and so changes all of its state.
 *
 * What they leave: interrupts off, silence, no sprites, the engine's own
 * handler, an empty tilemap, the same Layer 2 buffer shown, with a black playfield
 * under the panel and the clip window at the panel. Load a stage next: its tiles, its pictures and
 * its palette are gone. briefing_run leaves the stage's data and pictures
 * loaded. The common data and pictures stay.
 *
 * score is 4 bytes, BCD, lowest first, as `score` in game.h. ending_run adds
 * the original's bonus to it.
 *
 * The bank of these screens, BANK_FRONT, keeps its variables between the calls.
 * screens_reset (inside.h) sets those that a screen needs at their start. */
#ifndef FRONT_H
#define FRONT_H

#include <stdint.h>

#define BANK_FRONT    3             /* pages 6 and 7 */

void title_run(void);
void briefing_run(uint8_t stage);
void gameover_run(uint8_t *score);
void ending_run(uint8_t *score);

/* The controls that the player chose. controls_read returns what is held, as
 * IN_* bits. The first five are not read from keys when there is a joystick. */
#define CONTROL_KEYS  8
extern uint8_t controls_joystick;
extern uint8_t controls[CONTROL_KEYS];  /* quit, pause, turbo, gear, gas, brake,
                                           left, right, as the original's codes */
extern uint8_t controls_chosen;
uint8_t controls_read(void);

#endif

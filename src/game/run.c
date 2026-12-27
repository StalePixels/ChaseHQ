/* The engine in main memory: the loop, the frame interrupt, and the way
 * between the banks. */
#include <stdint.h>
#include <string.h>
#include <arch/zxn.h>
#include <intrinsic.h>

#include "irq/irq.h"
#include "mem/mem.h"
#include "front/front.h"
#include "game/game.h"
#include "game/sound.h"

#define BEAM_OUT      192           /* the line under the playfield */
#define BEAM_SPARE    12            /* too late to start on the sprites, lines
                                       before the frame's end */
#define STAGES        5
#define CREDITS       2             /* chances to go on, in a game */
#define FRAMES_MOST   5             /* the game slows down past this */

/* What the CPU has there at the start, and file calls need. */
#define PAGE_SYSTEM   10

static volatile uint16_t ticks;
uint16_t tick_line;
static uint8_t shown;               /* 16K bank on the screen */
static uint16_t frames_shown;
uint16_t frame_lines;               /* 312 at 50 Hz, about 262 at 60 */
static uint16_t beam_late;
static uint8_t frame_steps;         /* steps in a frame, 1/256: fewer at 60 Hz */
static uint8_t step_part;
static uint8_t vectors[63];         /* 32 of them, from a multiple of 32 */

static void frame(void)
{
    ++ticks;
    sound_frame();
}

static uint16_t video_line(void)
{
    uint8_t high, low;

    do {
        high = ZXN_READ_REG(REG_ACTIVE_VIDEO_LINE_H);
        low = ZXN_READ_REG(REG_ACTIVE_VIDEO_LINE_L);
    } while (high != ZXN_READ_REG(REG_ACTIVE_VIDEO_LINE_H));
    return ((uint16_t)(high & 1) << 8) | low;
}

static void picture(void)
{
    if (tunnel_near)
        sp_far16(tunnel_find, SP_BANK16(BANK_GAME));
    sp_far16(draw, SP_BANK16(BANK_GVIEW));
    if (tunnel_end)
        sp_far16(tunnel_draw, SP_BANK16(BANK_GAME));
    sp_far16(hud_draw, SP_BANK16(BANK_GHUD));
}

/* Shows the picture. The road is on the hidden Layer 2, but there is one set of
 * sprites. So both change after the beam has drawn the last row of the
 * playfield and before it comes back to the first one. Returns how many frames
 * it is since the last picture. */
static uint8_t show_picture(void)
{
    uint16_t line, now;

    do
        line = video_line();
    while (line < BEAM_OUT || line > beam_late);
    ZXN_NEXTREGA(REG_LAYER_2_RAM_PAGE, L2_BANK + L2_BACK - shown);
    ZXN_NEXTREGA(REG_LAYER_2_SHADOW_RAM_PAGE, shown);
    shown = L2_BANK + L2_BACK - shown;
    /* the frame's interrupt can still be to come */
    now = ticks;
    if (line < tick_line)
        ++now;
    line = now - frames_shown;
    frames_shown = now;
    sp_far16(sprites_send, SP_BANK16(BANK_GVIEW));
    sp_far16(hud_lights, SP_BANK16(BANK_GHUD));
    return line > 255 ? 255 : (uint8_t)line;
}

#define VIEW_STEP     9
#define L2_SHOWN      0x02          /* port 0x123B */

/* Makes the sprites of a stage, which briefing_run has loaded. */
static void stage_load(void)
{
    intrinsic_di();
    sound_quiet();
    /* The copper writes the sky's colour. Between two writes of a palette load
     * that moves the palette index. */
    ZXN_NEXTREG(REG_COPPER_CONTROL_H, 0);
    ZXN_NEXTREGA(REG_SPRITE_LAYER_SYSTEM, 0x40 | RSLS_LAYER_PRIORITY_USL);         /* no sprites */
    sp_far16(hud_wait, SP_BANK16(BANK_GHUD));
    view_step = VIEW_STEP - 1;
    do {
        ZXN_WRITE_MMU2(PAGE_SYSTEM);
        ZXN_WRITE_MMU3(PAGE_SYSTEM + 1);
        load_palette(SET_COMMON, RPC_SELECT_LAYER_2_PALETTE_0);
        load_palette(SET_STAGE1 + stage - 1, RPC_SELECT_LAYER_2_PALETTE_0);
        ++view_step;
    } while (sp_far16(view_stage, SP_BANK16(BANK_GSET)));
    sp_far16(sprites_reset, SP_BANK16(BANK_GVIEW));
    sp_far16(road_reset, SP_BANK16(BANK_GVIEW));
}

/* One try at a stage, from its start to stage_end. */
static void stage_play(void)
{
    uint8_t n, paused = 0, panel_late = 0;
    uint16_t steps;

    sp_far16(stage_begin, SP_BANK16(BANK_GAME));
    sp_far16(hud_stage, SP_BANK16(BANK_GHUD));
    sound_start();
    intrinsic_ei();
    sp_far16(project, SP_BANK16(BANK_GVIEW));
    picture();
    show_picture();
    ZXN_NEXTREGA(REG_SPRITE_LAYER_SYSTEM, 0x40 | RSLS_LAYER_PRIORITY_USL | RSLS_SPRITES_VISIBLE);         /* and with them */
    IO_123B = L2_SHOWN;
    step_part = 0;

    n = 1;
    while (!stage_end) {
        if (n > FRAMES_MOST)
            n = FRAMES_MOST;
        steps = (uint16_t)n * (frame_steps ? frame_steps : 256) + step_part;
        step_part = (uint8_t)steps;
        n = (uint8_t)(steps >> 8);
        while (n--) {
            sp_far16(step, SP_BANK16(BANK_GAME));
            if (step_in_pass < PASS_STEPS && n)
                continue;
            sp_far16(project, SP_BANK16(BANK_GVIEW));
            if (step_in_pass == PASS_STEPS) {
                sp_far16(pass, SP_BANK16(BANK_GAME));
                panel_late = 2;
            }
        }
        /* the panel's work comes after a picture without a pass */
        if (panel_late && !--panel_late)
            sp_far16(hud_pass, SP_BANK16(BANK_GHUD));
        picture();
        n = show_picture();
        if (!(input_raw & IN_PAUSE)) {
            paused = 0;
        } else if (!paused) {
            paused = 1;
            sound_hold(1);
            while (input_raw & IN_PAUSE)
                sp_far16(keys, SP_BANK16(BANK_GAME));
            while (!input_raw)
                sp_far16(keys, SP_BANK16(BANK_GAME));
            input_tapped = 0;
            sound_hold(0);
            show_picture();
            n = 1;
        }
    }
    sound_quiet();
}

void game_run(void)
{
    uint8_t *table = (uint8_t *)(((uint16_t)vectors + 31) & 0xFFE0);

    shown = L2_BANK;
    ZXN_NEXTREG(REG_LAYER_2_SHADOW_RAM_PAGE, L2_BACK);

    load_group(GROUP_COMMON);
    load_group(GROUP_SPEECH);
    load_group(GROUP_TITLE);
    stage = 1;
    sp_far16(hud_init, SP_BANK16(BANK_GHUD));
    sp_far16(view_init, SP_BANK16(BANK_GSET));
    sp_far16(road_rows_make, SP_BANK16(BANK_GHUD));
    if (sp_video_is_60hz()) {
        frame_lines = 262;
        frame_steps = 213;
        frame_bytes = 65;
    } else {
        frame_lines = 312;
        frame_steps = 0;
        frame_bytes = 78;
    }
    sp_far16(effects_make, SP_BANK16(BANK_GHUD));
    sound_init();

    sp_irq_im2_on(table, frame);
    intrinsic_halt();
    tick_line = video_line();
    beam_late = frame_lines - BEAM_SPARE;
    for (;;) {
        title_run();
        stage = 1;
        credits = CREDITS;
        retries = 0;
        memset(score, 0, sizeof(score));
        for (;;) {
            briefing_run(stage);
            stage_load();
            stage_play();
            intrinsic_di();
            if (stage_end != END_CAUGHT)
                break;
            if (stage == STAGES) {
                ending_run(score);
                break;
            }
            ++stage;
        }
        if (stage_end == END_OVER)
            gameover_run(score);
    }
}

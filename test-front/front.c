/* The test entry of the front: the start-up of the program and the engine's
 * own, then the screen that the scenario asks for in front_test. */
#include <stdint.h>
#include <string.h>
#include <arch/zxn.h>
#include <intrinsic.h>

#include "irq/irq.h"
#include "mem/mem.h"
#include "front/inside.h"

typedef struct {
    volatile uint8_t run;           /* RUN_*, written by the scenario */
    volatile uint8_t arg;           /* the stage */
    volatile uint8_t runs;          /* calls that have come back */
    volatile uint8_t calls;         /* calls made */
} front_test_t;
front_test_t front_test;

#define RUN_TITLE     1
#define RUN_BRIEFING  2
#define RUN_GAMEOVER  3
#define RUN_ENDING    4

static uint8_t vectors[63];
static uint16_t ticks;

static void frame(void)
{
    ++ticks;
}

static void engine_begin(void)
{
    uint8_t *table = (uint8_t *)(((uint16_t)vectors + 31) & 0xFFE0);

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
        frame_bytes = 65;
    } else {
        frame_lines = 312;
        frame_bytes = 78;
    }
    sp_far16(effects_make, SP_BANK16(BANK_GHUD));
    sound_init();
    credits = 2;
    sp_irq_im2_on(table, frame);
    intrinsic_halt();
    tick_line = video_line();
}

/* A stage as it is when a game is over: its data, its pictures and its tiles. */
static void stage_make(void)
{
    files_map();
    load_group(GROUP_STAGE1 + stage - 1);
    view_step = 8;
    do {
        files_map();
        load_palette(SET_COMMON, RPC_SELECT_LAYER_2_PALETTE_0);
        load_palette(SET_STAGE1 + stage - 1, RPC_SELECT_LAYER_2_PALETTE_0);
        ++view_step;
    } while (sp_far16(view_stage, SP_BANK16(BANK_GSET)));
    sp_far16(sprites_reset, SP_BANK16(BANK_GVIEW));
    sp_far16(road_reset, SP_BANK16(BANK_GVIEW));
}

/* The program waits here: front.lua knows it by its address in the link map. */
static uint8_t run_wait(void)
{
    uint8_t what;

    while (!(what = front_test.run))
        ;
    front_test.run = 0;
    return what;
}

int main(void)
{
    uint8_t what;

    intrinsic_di();
    ZXN_NEXTREG(REG_TURBO_MODE, 0x03);      /* 28 MHz */
    sp_far8(boot_run, PAGE_BOOT);
    engine_begin();
    for (;;) {
        what = run_wait();
        ++front_test.calls;
        if (front_test.arg)
            stage = front_test.arg;
        switch (what) {
        case RUN_TITLE:
            title_run();
            break;
        case RUN_BRIEFING:
            briefing_run(stage);
            break;
        case RUN_GAMEOVER:
            intrinsic_di();
            stage_make();
            gameover_run(score);
            break;
        case RUN_ENDING:
            ending_run(score);
            break;
        }
        ++front_test.runs;
    }
}
